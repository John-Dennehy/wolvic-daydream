/* -*- Mode: C++; tab-width: 20; indent-tabs-mode: nil; c-basic-offset: 2 -*-
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include <algorithm>

#include "DeviceDelegateGoogleVR.h"
#include "DeviceUtils.h"
#include "ElbowModel.h"

#include "vrb/CameraEye.h"
#include "vrb/Color.h"
#include "vrb/ConcreteClass.h"
#include "vrb/GLError.h"
#include "vrb/Logger.h"
#include "vrb/Matrix.h"
#include "vrb/Quaternion.h"
#include "vrb/RenderContext.h"
#include "vrb/Vector.h"

#include "vr/gvr/capi/include/gvr.h"
#include "vr/gvr/capi/include/gvr_controller.h"

#include <GLES3/gl3.h>
#include <vector>

namespace {

const vrb::Vector kAverageHeight(0.0f, 1.7f, 0.0f);
// The Daydream controller is the only controller supported by GVR.
const int32_t kControllerIndex = 0;
// 50ms into the future is what the GVR docs recommend for head pose prediction.
const int64_t kHeadPredictionNanos = 50000000;
// Daydream phones run the display at 60Hz in VR mode.
const int64_t kFramePeriodNanos = 16666667;
const int kDefaultImmersiveScalePercent = 60;
const int kMinImmersiveScalePercent = 40;

}

namespace crow {

struct DeviceDelegateGoogleVR::State {
  vrb::RenderContextWeak context;
  gvr_context* gvr;
  gvr_controller_context* controllerContext;
  gvr_controller_state* controllerState;
  device::RenderMode renderMode;
  gvr_buffer_viewport_list* viewportList;
  gvr_buffer_viewport* leftViewport;
  gvr_buffer_viewport* rightViewport;
  gvr_mat4f gvrHeadMatrix;
  // With one frame ahead prediction, the WebXR frame being shown was rendered with the
  // pose from the previous StartFrame, so that is the pose GVR must reproject from.
  gvr_mat4f prevGvrHeadMatrix;
  DeviceDelegate::FramePrediction framePrediction;
  vrb::Matrix headMatrix;
  gvr_swap_chain* swapChain;
  gvr_frame* frame;
  gvr_sizei maxRenderSize;
  gvr_sizei immersiveSize;
  // WebXR render size, as a percentage of each dimension of maxRenderSize. Set by the user.
  int immersiveScalePercent;
  // The size requested for the current swap chain (GVR might allocate a different one).
  gvr_sizei requestedSize;
  gvr_sizei frameBufferSize;
  float near;
  float far;
  bool sixDofHead;
  bool glInitialized;
  vrb::Color clearColor;
  vrb::CameraEyePtr cameras[2];
  ElbowModelPtr elbow;
  ElbowModel::HandEnum hand;
  ControllerDelegatePtr controllerDelegate;
  bool controllerEnabled;
  bool controllerClicked;
  bool controllerTouched;
  bool controllerAppPressed;
  ImmersiveDisplayPtr immersiveDisplay;
  bool lastSubmitDiscarded;
  vrb::Matrix reorientMatrix;
  DeviceDelegate::ReorientClient* reorientClient;

  State()
      : gvr(nullptr)
      , controllerContext(nullptr)
      , controllerState(nullptr)
      , renderMode(device::RenderMode::StandAlone)
      , viewportList(nullptr)
      , leftViewport(nullptr)
      , rightViewport(nullptr)
      , swapChain(nullptr)
      , frame(nullptr)
      , near(0.1f)
      , far(100.f)
      , sixDofHead(false)
      , glInitialized(false)
      , hand(ElbowModel::HandEnum::Right)
      , controllerEnabled(false)
      , controllerClicked(false)
      , controllerTouched(false)
      , controllerAppPressed(false)
      , lastSubmitDiscarded(false)
      , reorientMatrix(vrb::Matrix::Identity())
      , reorientClient(nullptr)
  {
    gvrHeadMatrix = {};
    prevGvrHeadMatrix = {};
    framePrediction = DeviceDelegate::FramePrediction::NO_FRAME_AHEAD;
    headMatrix = vrb::Matrix::Identity();
    maxRenderSize = {0, 0};
    immersiveSize = {0, 0};
    immersiveScalePercent = kDefaultImmersiveScalePercent;
    requestedSize = {0, 0};
    frameBufferSize = {0, 0};
  }

  void CheckError(const char* aWhere) {
    if (!gvr) {
      return;
    }
    const int32_t error = gvr_get_error(gvr);
    if (error != GVR_ERROR_NONE) {
      VRB_ERROR("GVR ERROR: %s at %s", gvr_get_error_string(error), aWhere);
      gvr_clear_error(gvr);
    }
  }

  void Initialize() {
    vrb::RenderContextPtr render = context.lock();
    if (!render || !gvr) {
      return;
    }
    vrb::CreationContextPtr create = render->GetRenderThreadCreationContext();
    cameras[device::EyeIndex(device::Eye::Left)] = vrb::CameraEye::Create(create);
    cameras[device::EyeIndex(device::Eye::Right)] = vrb::CameraEye::Create(create);
    elbow = ElbowModel::Create();
    gvr_refresh_viewer_profile(gvr);
    viewportList = gvr_buffer_viewport_list_create(gvr);
    leftViewport = gvr_buffer_viewport_create(gvr);
    rightViewport = gvr_buffer_viewport_create(gvr);
    CheckError("Initialize");
  }

  void Shutdown() {
    if (controllerContext) {
      gvr_controller_pause(controllerContext);
      gvr_controller_destroy(&controllerContext);
      controllerContext = nullptr;
    }
    if (controllerState) {
      gvr_controller_state_destroy(&controllerState);
      controllerState = nullptr;
    }
    frame = nullptr;
    if (swapChain) {
      gvr_swap_chain_destroy(&swapChain);
      swapChain = nullptr;
    }
    if (leftViewport) {
      gvr_buffer_viewport_destroy(&leftViewport);
      leftViewport = nullptr;
    }
    if (rightViewport) {
      gvr_buffer_viewport_destroy(&rightViewport);
      rightViewport = nullptr;
    }
    if (viewportList) {
      gvr_buffer_viewport_list_destroy(&viewportList);
      viewportList = nullptr;
    }
    // The gvr_context itself is owned by the Java GvrApi.
    gvr = nullptr;
  }

  void UpdateHandedness() {
    if (!gvr) {
      return;
    }
    const gvr_user_prefs* prefs = gvr_get_user_prefs(gvr);
    if (prefs) {
      hand = (gvr_user_prefs_get_controller_handedness(prefs) == GVR_CONTROLLER_RIGHT_HANDED)
                 ? ElbowModel::HandEnum::Right : ElbowModel::HandEnum::Left;
    } else {
      hand = ElbowModel::HandEnum::Right;
    }
  }

  void InitializeControllers() {
    if (!gvr || controllerContext) {
      return;
    }
    int32_t options = gvr_controller_get_default_options();
    options |= GVR_CONTROLLER_ENABLE_GYRO | GVR_CONTROLLER_ENABLE_ACCEL;
    controllerContext = gvr_controller_create_and_init(options, gvr);
    if (!controllerContext) {
      VRB_ERROR("Failed to create the GVR controller context");
      return;
    }
    controllerState = gvr_controller_state_create();
    gvr_controller_resume(controllerContext);
    UpdateHandedness();
    CheckError("InitializeControllers");
  }

  gvr_sizei GetRecommendedImmersiveModeSize() const {
    // GVR SDK states that the maximum effective render target size can be very large.
    // Most applications need to scale down to compensate.
    // The Snapdragon 835 throttles quickly in a headset (and drops frames, which shows as
    // black flashes), so the default is 60% of each dimension: about a third of the pixels.
    // The user can raise it, up to the full size, in the display settings.
    gvr_sizei result;
    // Keep the width even: it holds both eyes, and an odd width makes the swap chain get
    // recreated as soon as Gecko reports its (per eye) texture size.
    result.width = ((immersiveScalePercent * maxRenderSize.width) / 100) & ~1;
    result.height = (immersiveScalePercent * maxRenderSize.height) / 100;
    return result;
  }

  // Makes the next WebXR session start at the recommended size. Gecko sizes its framebuffer
  // from the eye resolution when a session starts, so this must not happen during a session.
  void ResetImmersiveSize() {
    if (!glInitialized || maxRenderSize.width <= 0 || maxRenderSize.height <= 0) {
      return;
    }
    immersiveSize = GetRecommendedImmersiveModeSize();
    if (immersiveDisplay) {
      immersiveDisplay->SetEyeResolution(immersiveSize.width / 2, immersiveSize.height);
    }
  }

  gvr_sizei GetBrowsingModeSize() const {
    // 2D browsing renders with 2x MSAA: 8/10ths of each dimension keeps text sharp
    // while cutting the GPU load by about a third.
    gvr_sizei result;
    result.width = (8 * maxRenderSize.width) / 10;
    result.height = (8 * maxRenderSize.height) / 10;
    return result;
  }

  void CreateSwapChain() {
    if (!gvr) {
      return;
    }
    // Any outstanding frame belongs to the swap chain that is about to be destroyed.
    if (frame) {
      if (swapChain && viewportList) {
        gvr_frame_submit(&frame, viewportList, gvrHeadMatrix);
      }
      frame = nullptr;
    }
    lastSubmitDiscarded = false;
    if (swapChain) {
      // gvr_swap_chain_destroy will set the pointer to null.
      gvr_swap_chain_destroy(&swapChain);
    }
    gvr_buffer_spec* spec = gvr_buffer_spec_create(gvr);
    if (renderMode == device::RenderMode::Immersive) {
      requestedSize = (immersiveSize.width > 0 && immersiveSize.height > 0) ? immersiveSize : maxRenderSize;
      gvr_buffer_spec_set_size(spec, requestedSize);
      gvr_buffer_spec_set_samples(spec, 0);
      gvr_buffer_spec_set_color_format(spec, GVR_COLOR_FORMAT_RGBA_8888);
      gvr_buffer_spec_set_depth_stencil_format(spec, GVR_DEPTH_STENCIL_FORMAT_DEPTH_16);
    } else {
      requestedSize = GetBrowsingModeSize();
      gvr_buffer_spec_set_size(spec, requestedSize);
      gvr_buffer_spec_set_samples(spec, 2);
      gvr_buffer_spec_set_color_format(spec, GVR_COLOR_FORMAT_RGBA_8888);
      gvr_buffer_spec_set_depth_stencil_format(spec, GVR_DEPTH_STENCIL_FORMAT_DEPTH_24);
    }

    const gvr_buffer_spec* specs[1] = { spec };
    swapChain = gvr_swap_chain_create(gvr, specs, 1);
    gvr_buffer_spec_destroy(&spec);
    if (!swapChain) {
      VRB_ERROR("Failed to create the GVR swap chain");
      CheckError("CreateSwapChain");
      return;
    }
    gvr_get_recommended_buffer_viewports(gvr, viewportList);
    frameBufferSize = gvr_swap_chain_get_buffer_size(swapChain, 0);
    VRB_LOG("GVR swap chain %dx%d", frameBufferSize.width, frameBufferSize.height);

    // WebXR pages size their framebuffer from the eye resolution. Only advertise the immersive
    // swap chain size: the (larger, multisampled) browsing size would make Gecko render WebXR
    // at that size if a session started while browsing.
    if (immersiveDisplay && renderMode == device::RenderMode::Immersive) {
      immersiveDisplay->SetEyeResolution(frameBufferSize.width / 2, frameBufferSize.height);
    }
    CheckError("CreateSwapChain");
  }

  void SetRenderMode(const device::RenderMode aMode) {
    if (aMode == renderMode) {
      return;
    }
    renderMode = aMode;
    if (renderMode != device::RenderMode::Immersive) {
      // The WebXR session has ended: pick up any resolution change for the next one.
      ResetImmersiveSize();
    }
    if (glInitialized) {
      CreateSwapChain();
    }
  }

  void UpdateCameras() {
    gvr_mat4f eyes[GVR_NUM_EYES];
    for (int32_t index = 0; index < GVR_NUM_EYES; index++) {
      eyes[index] = gvr_get_eye_from_head_matrix(gvr, index);
      // GVR gives eye-from-head, we need head-from-eye: the translation is inverted.
      const vrb::Matrix eyeTransform = vrb::Matrix::Translation(
          vrb::Vector(-eyes[index].m[0][3], -eyes[index].m[1][3], -eyes[index].m[2][3]));
      cameras[index]->SetEyeTransform(eyeTransform);
      cameras[index]->SetHeadTransform(headMatrix);
    }

    if (!viewportList || !leftViewport || !rightViewport) {
      VRB_ERROR("GVR viewports have not been created");
      return;
    }

    gvr_get_recommended_buffer_viewports(gvr, viewportList);
    gvr_buffer_viewport_list_get_item(viewportList, 0, leftViewport);
    gvr_buffer_viewport_list_get_item(viewportList, 1, rightViewport);

    gvr_rectf fovs[GVR_NUM_EYES];
    fovs[GVR_LEFT_EYE] = gvr_buffer_viewport_get_source_fov(leftViewport);
    fovs[GVR_RIGHT_EYE] = gvr_buffer_viewport_get_source_fov(rightViewport);

    for (int32_t index = 0; index < GVR_NUM_EYES; index++) {
      cameras[index]->SetPerspective(
          vrb::Matrix::PerspectiveMatrixFromDegrees(fovs[index].left, fovs[index].right,
                                                    fovs[index].top, fovs[index].bottom,
                                                    near, far));
    }

    if (!immersiveDisplay) {
      return;
    }

    for (int32_t index = 0; index < GVR_NUM_EYES; index++) {
      const device::Eye which = (index == GVR_LEFT_EYE ? device::Eye::Left : device::Eye::Right);
      immersiveDisplay->SetEyeOffset(which, -eyes[index].m[0][3], -eyes[index].m[1][3], -eyes[index].m[2][3]);
      immersiveDisplay->SetEyeTransform(which, cameras[index]->GetEyeTransform());
      immersiveDisplay->SetFieldOfView(which, fovs[index].left, fovs[index].right, fovs[index].top,
                                       fovs[index].bottom);
    }
  }

  void DisableController() {
    if (!controllerEnabled) {
      return;
    }
    controllerEnabled = false;
    controllerClicked = false;
    controllerTouched = false;
    controllerAppPressed = false;
    if (controllerDelegate) {
      controllerDelegate->SetButtonState(kControllerIndex, ControllerDelegate::BUTTON_TOUCHPAD, device::kImmersiveButtonTrigger, false, false);
      controllerDelegate->SetButtonState(kControllerIndex, ControllerDelegate::BUTTON_APP, -1, false, false);
      controllerDelegate->EndTouch(kControllerIndex);
      controllerDelegate->SetSelectActionStop(kControllerIndex);
      controllerDelegate->SetEnabled(kControllerIndex, false);
    }
  }

  void EnableController() {
    controllerEnabled = true;
    controllerClicked = false;
    controllerTouched = false;
    controllerAppPressed = false;
    VRB_LOG("Daydream controller connected");
    controllerDelegate->SetEnabled(kControllerIndex, true);
    controllerDelegate->SetControllerType(kControllerIndex, device::GoogleVR);
    controllerDelegate->SetTargetRayMode(kControllerIndex, device::TargetRayMode::TrackedPointer);
    controllerDelegate->SetMode(kControllerIndex, ControllerMode::Device);
    controllerDelegate->SetAimEnabled(kControllerIndex, true);
    controllerDelegate->SetCapabilityFlags(kControllerIndex, device::Orientation | device::PositionEmulated);
    controllerDelegate->SetButtonCount(kControllerIndex, 1);
  }

  // Polls the Daydream controller and forwards its state to the ControllerDelegate. It must run
  // after the head pose has been updated because the elbow model needs it.
  // aRawHead is the head transform without the average height applied.
  void UpdateControllers(const vrb::Matrix& aRawHead) {
    if (!controllerContext || !controllerState || !controllerDelegate) {
      return;
    }
    if (gvr_controller_get_count(controllerContext) < 1) {
      DisableController();
      return;
    }
    gvr_controller_state_update(controllerContext, kControllerIndex, controllerState);
    if (gvr_controller_state_get_connection_state(controllerState) != GVR_CONTROLLER_CONNECTED) {
      DisableController();
      return;
    }
    if (!controllerEnabled) {
      EnableController();
    }

    // Home button long press: GVR already recentered its tracking space, so recenter the UI too.
    if (gvr_controller_state_get_recentered(controllerState) && renderMode == device::RenderMode::StandAlone) {
      if (reorientClient) {
        reorientClient->OnReorient();
      }
      reorientMatrix = DeviceUtils::CalculateReorientationMatrix(aRawHead, kAverageHeight);
    }

    const gvr_quatf ori = gvr_controller_state_get_orientation(controllerState);
    vrb::Matrix transform = vrb::Matrix::Rotation(vrb::Quaternion(ori.qx, ori.qy, ori.qz, ori.qw));
    transform = elbow->GetTransform(hand, headMatrix, transform);
    controllerDelegate->SetTransform(kControllerIndex, transform);
    controllerDelegate->SetLeftHanded(kControllerIndex, hand == ElbowModel::HandEnum::Left);

    // Touchpad: click is the primary action, touch position drives scrolling.
    const bool clicked = gvr_controller_state_get_button_state(controllerState, GVR_CONTROLLER_BUTTON_CLICK);
    const bool touched = gvr_controller_state_is_touching(controllerState);
    float axes[2] = { 0.0f, 0.0f };
    if (touched) {
      const gvr_vec2f pos = gvr_controller_state_get_touch_pos(controllerState);
      axes[0] = pos.x * 2.0f - 1.0f;
      axes[1] = pos.y * 2.0f - 1.0f;
      // GVR has y growing downwards, like the rest of the platforms Wolvic scrolls with y up.
      controllerDelegate->SetTouchPosition(kControllerIndex, pos.x, 1.0f - pos.y);
    } else if (controllerTouched) {
      controllerDelegate->EndTouch(kControllerIndex);
    }
    controllerTouched = touched;
    controllerDelegate->SetButtonState(kControllerIndex, ControllerDelegate::BUTTON_TOUCHPAD, device::kImmersiveButtonTrigger, clicked, touched);
    controllerDelegate->SetAxes(kControllerIndex, axes, 2);
    if (clicked != controllerClicked) {
      controllerClicked = clicked;
      if (clicked && renderMode == device::RenderMode::Immersive) {
        controllerDelegate->SetSelectActionStart(kControllerIndex);
      } else {
        controllerDelegate->SetSelectActionStop(kControllerIndex);
      }
    }

    // App button acts as "back" for now.
    const bool appPressed = gvr_controller_state_get_button_state(controllerState, GVR_CONTROLLER_BUTTON_APP);
    if (appPressed != controllerAppPressed) {
      controllerAppPressed = appPressed;
      controllerDelegate->SetButtonState(kControllerIndex, ControllerDelegate::BUTTON_APP, -1, appPressed, appPressed);
    }
  }
};

DeviceDelegateGoogleVRPtr
DeviceDelegateGoogleVR::Create(vrb::RenderContextPtr& aContext, void* aGVRContext) {
  DeviceDelegateGoogleVRPtr result = std::make_shared<vrb::ConcreteClass<DeviceDelegateGoogleVR, DeviceDelegateGoogleVR::State> >();
  result->m.context = aContext;
  result->m.gvr = (gvr_context*) aGVRContext;
  result->m.Initialize();
  return result;
}

device::DeviceType
DeviceDelegateGoogleVR::GetDeviceType() {
  return device::GoogleVR;
}

void
DeviceDelegateGoogleVR::SetRenderMode(const device::RenderMode aMode) {
  m.SetRenderMode(aMode);
}

device::RenderMode
DeviceDelegateGoogleVR::GetRenderMode() {
  return m.renderMode;
}

void
DeviceDelegateGoogleVR::RegisterImmersiveDisplay(ImmersiveDisplayPtr aDisplay) {
  m.immersiveDisplay = std::move(aDisplay);

  if (!m.immersiveDisplay || !m.gvr) {
    return;
  }

  m.immersiveDisplay->SetDeviceName("Daydream");
  // Only 3DoF + neck model: position is emulated. Never advertise AR.
  m.immersiveDisplay->SetCapabilityFlags(device::PositionEmulated | device::Orientation | device::Present |
                                         device::InlineSession | device::ImmersiveVRSession);
  m.immersiveDisplay->SetSittingToStandingTransform(vrb::Matrix::Translation(kAverageHeight));
  m.immersiveDisplay->SetNativeFramebufferScaleFactor(1.0f);
  m.immersiveDisplay->SetBlendModes({ device::BlendMode::Opaque });
  const gvr_sizei size = m.GetRecommendedImmersiveModeSize();
  m.immersiveDisplay->SetEyeResolution(size.width / 2, size.height);
  m.immersiveDisplay->CompleteEnumeration();
  if (m.glInitialized) {
    m.UpdateCameras();
  }
}

void
DeviceDelegateGoogleVR::SetImmersiveSize(const uint32_t aEyeWidth, const uint32_t aEyeHeight) {
  const gvr_sizei recommendedSize = m.GetRecommendedImmersiveModeSize();

  uint32_t targetWidth = (uint32_t) m.immersiveSize.width;
  uint32_t targetHeight = (uint32_t) m.immersiveSize.height;

  // aEyeWidth is per eye, the swap chain holds both eyes side by side.
  DeviceUtils::GetTargetImmersiveSize(aEyeWidth * 2, aEyeHeight, (uint32_t) recommendedSize.width, (uint32_t) recommendedSize.height,
                                      (uint32_t) m.maxRenderSize.width, (uint32_t) m.maxRenderSize.height, targetWidth, targetHeight);

  // The swap chain is recreated in the next StartFrame call.
  m.immersiveSize.width = (int32_t) targetWidth;
  m.immersiveSize.height = (int32_t) targetHeight;
}

void
DeviceDelegateGoogleVR::SetImmersiveResolutionScale(const int aPercent) {
  const int percent = std::max(kMinImmersiveScalePercent, std::min(aPercent, 100));
  if (percent == m.immersiveScalePercent) {
    return;
  }
  m.immersiveScalePercent = percent;
  VRB_LOG("WebXR resolution set to %d%% of the maximum", percent);
  // During a WebXR session the change applies from the next session.
  if (m.renderMode != device::RenderMode::Immersive) {
    m.ResetImmersiveSize();
  }
}

GestureDelegateConstPtr
DeviceDelegateGoogleVR::GetGestureDelegate() {
  return nullptr;
}

vrb::CameraPtr
DeviceDelegateGoogleVR::GetCamera(const device::Eye aWhich) {
  const int32_t index = device::EyeIndex(aWhich);
  if (index < 0) { return nullptr; }
  return m.cameras[index];
}

const vrb::Matrix&
DeviceDelegateGoogleVR::GetHeadTransform() const {
  return m.cameras[0]->GetHeadTransform();
}

const vrb::Matrix&
DeviceDelegateGoogleVR::GetReorientTransform() const {
  return m.reorientMatrix;
}

void
DeviceDelegateGoogleVR::SetReorientTransform(const vrb::Matrix& aMatrix) {
  m.reorientMatrix = aMatrix;
}

void
DeviceDelegateGoogleVR::Reorient(const vrb::Matrix& aTransform, ReorientMode aMode) {
  switch (aMode) {
    case ReorientMode::SIX_DOF:
      m.reorientMatrix = DeviceUtils::CalculateReorientationMatrixOnHeadLock(aTransform, GetHeadTransform().GetTranslation());
      break;
    case ReorientMode::NO_ROLL:
      m.reorientMatrix = DeviceUtils::CalculateReorientationMatrixWithoutRoll(aTransform, GetHeadTransform().GetTranslation());
      break;
    default:
      VRB_ERROR("Unsupported reorient mode %d", (int) aMode);
  }
}

void
DeviceDelegateGoogleVR::SetClearColor(const vrb::Color& aColor) {
  m.clearColor = aColor;
}

void
DeviceDelegateGoogleVR::SetClipPlanes(const float aNear, const float aFar) {
  m.near = aNear;
  m.far = aFar;
}

void
DeviceDelegateGoogleVR::SetControllerDelegate(ControllerDelegatePtr& aController) {
  m.controllerDelegate = aController;
  m.controllerEnabled = false;
  if (!m.controllerDelegate) {
    return;
  }
  m.controllerDelegate->CreateController(kControllerIndex, 0, "Daydream Controller");
}

void
DeviceDelegateGoogleVR::ReleaseControllerDelegate() {
  m.controllerDelegate = nullptr;
  m.controllerEnabled = false;
}

int32_t
DeviceDelegateGoogleVR::GetControllerModelCount() const {
  return 1;
}

const std::string
DeviceDelegateGoogleVR::GetControllerModelName(const int32_t aModelIndex) const {
  static const std::string name("vr_controller_daydream.obj");
  return aModelIndex == 0 ? name : "";
}

void
DeviceDelegateGoogleVR::SetHitDistance(const float aDistance) {
  if (!m.controllerDelegate) {
    return;
  }
  // Scale the beam so it reaches all the way to the pointer.
  vrb::Matrix beamTransform = vrb::Matrix::Identity();
  beamTransform.ScaleInPlace(vrb::Vector(1.0f, 1.0f, aDistance));
  m.controllerDelegate->SetBeamTransform(kControllerIndex, beamTransform);
}

void
DeviceDelegateGoogleVR::ProcessEvents() {
  // The controller is polled in StartFrame() once the head pose is known.
}

bool
DeviceDelegateGoogleVR::SupportsFramePrediction(FramePrediction aPrediction) const {
  // ONE_FRAME_AHEAD lets Gecko render the next WebXR frame while this one is being blitted.
  return true;
}

void
DeviceDelegateGoogleVR::StartFrame(const FramePrediction aPrediction) {
  mShouldRender = false;
  m.reorientClient = mReorientClient;
  if (!m.gvr || !m.glInitialized || !m.swapChain) {
    return;
  }
  if (m.renderMode == device::RenderMode::Immersive &&
      !m.lastSubmitDiscarded &&
      (m.immersiveSize.width != m.requestedSize.width || m.immersiveSize.height != m.requestedSize.height)) {
    m.CreateSwapChain();
    if (!m.swapChain) {
      return;
    }
  }

  // Head pose, predicted for the time when this frame will be displayed. With one frame ahead
  // prediction the pose is used for the next WebXR frame, which is shown one frame later.
  m.framePrediction = aPrediction;
  m.prevGvrHeadMatrix = m.gvrHeadMatrix;
  gvr_clock_time_point when = gvr_get_time_point_now();
  when.monotonic_system_time_nanos += kHeadPredictionNanos;
  if (aPrediction == FramePrediction::ONE_FRAME_AHEAD) {
    when.monotonic_system_time_nanos += kFramePeriodNanos;
  }
  m.gvrHeadMatrix = gvr_get_head_space_from_start_space_transform(m.gvr, when);
  if (!m.sixDofHead) {
    m.gvrHeadMatrix = gvr_apply_neck_model(m.gvr, m.gvrHeadMatrix, 1.0f);
  }
  // GVR provides head-from-start, we need start-from-head.
  const vrb::Matrix rawHead = vrb::Matrix::FromRowMajor(m.gvrHeadMatrix.m).Inverse();
  m.headMatrix = rawHead;
  if (m.renderMode == device::RenderMode::StandAlone) {
    m.headMatrix.TranslateInPlace(kAverageHeight);
  }
  m.UpdateControllers(rawHead);
  m.UpdateCameras();

  if (!m.frame || !m.lastSubmitDiscarded) {
    m.frame = gvr_swap_chain_acquire_frame(m.swapChain);
    if (!m.frame) {
      // Sometimes the swap chain seems to not be initialized correctly so that
      // frames can not be acquired. Recreating the swap chain seems to fix the issue.
      VRB_ERROR("Unable to acquire GVR frame. Recreating swap chain.");
      m.CreateSwapChain();
      if (m.swapChain) {
        m.frame = gvr_swap_chain_acquire_frame(m.swapChain);
      }
    }
  }
  if (!m.frame) {
    m.CheckError("StartFrame");
    return;
  }
  m.lastSubmitDiscarded = false;

  gvr_frame_bind_buffer(m.frame, 0);
  VRB_GL_CHECK(glClearColor(m.clearColor.Red(), m.clearColor.Green(), m.clearColor.Blue(), m.clearColor.Alpha()));
  // The GL state is shared with the rest of the renderer: make sure it is what the scene expects.
  VRB_GL_CHECK(glDisable(GL_SCISSOR_TEST));
  VRB_GL_CHECK(glEnable(GL_BLEND));
  VRB_GL_CHECK(glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA));
  VRB_GL_CHECK(glEnable(GL_DEPTH_TEST));
  VRB_GL_CHECK(glEnable(GL_CULL_FACE));
  VRB_GL_CHECK(glDepthMask(GL_TRUE));
  mShouldRender = true;
}

static void
SetUpViewportAndClear(const gvr_sizei& aFrameBufferSize, const gvr_buffer_viewport* aViewport) {
  const gvr_rectf rect = gvr_buffer_viewport_get_source_uv(aViewport);
  const int left = static_cast<int>(rect.left * aFrameBufferSize.width);
  const int bottom = static_cast<int>(rect.bottom * aFrameBufferSize.height);
  const int width = static_cast<int>((rect.right - rect.left) * aFrameBufferSize.width);
  const int height = static_cast<int>((rect.top - rect.bottom) * aFrameBufferSize.height);
  VRB_GL_CHECK(glViewport(left, bottom, width, height));
  // Clear only this eye, then leave scissoring off because other passes (like layers rendered
  // to their own framebuffers) share the same GL context.
  VRB_GL_CHECK(glEnable(GL_SCISSOR_TEST));
  VRB_GL_CHECK(glScissor(left, bottom, width, height));
  VRB_GL_CHECK(glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT));
  VRB_GL_CHECK(glDisable(GL_SCISSOR_TEST));
}

void
DeviceDelegateGoogleVR::BindEye(const device::Eye aWhich) {
  if (!m.frame) {
    return;
  }
  // Other passes (e.g. the immersive blitter) may have changed the bound framebuffer.
  // Rebind only when needed, and unbind first: binding a buffer GVR still considers
  // bound makes it log "Previous buffer was not unbound" and take a slow path every frame.
  GLint currentFramebuffer = 0;
  VRB_GL_CHECK(glGetIntegerv(GL_FRAMEBUFFER_BINDING, &currentFramebuffer));
  if (currentFramebuffer != gvr_frame_get_framebuffer_object(m.frame, 0)) {
    gvr_frame_unbind(m.frame);
    gvr_frame_bind_buffer(m.frame, 0);
  }
  if (aWhich == device::Eye::Left) {
    SetUpViewportAndClear(m.frameBufferSize, m.leftViewport);
  } else if (aWhich == device::Eye::Right) {
    SetUpViewportAndClear(m.frameBufferSize, m.rightViewport);
  } else {
    VRB_ERROR("Unable to bind unknown eye type");
  }
}

void
DeviceDelegateGoogleVR::EndFrame(const FrameEndMode aMode) {
  mShouldRender = false;
  if (!m.frame) {
    return;
  }
  // The depth buffer is never read after the frame: tell the (tiled) GPU not to write it
  // back to memory.
  if (aMode != FrameEndMode::DISCARD) {
    GLint currentFramebuffer = 0;
    VRB_GL_CHECK(glGetIntegerv(GL_FRAMEBUFFER_BINDING, &currentFramebuffer));
    if (currentFramebuffer == gvr_frame_get_framebuffer_object(m.frame, 0)) {
      const GLenum depthAttachment = GL_DEPTH_ATTACHMENT;
      VRB_GL_CHECK(glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &depthAttachment));
    }
  }
  gvr_frame_unbind(m.frame);
  if (aMode == FrameEndMode::DISCARD) {
    // The frame stays acquired and it is reused by the next StartFrame.
    m.lastSubmitDiscarded = true;
    return;
  }
  m.lastSubmitDiscarded = false;
  // gvr_frame_submit takes ownership of the frame and nulls the pointer.
  const bool frameAhead = m.renderMode == device::RenderMode::Immersive &&
                          m.framePrediction == FramePrediction::ONE_FRAME_AHEAD;
  gvr_frame_submit(&m.frame, m.viewportList, frameAhead ? m.prevGvrHeadMatrix : m.gvrHeadMatrix);
  m.frame = nullptr;
  m.CheckError("EndFrame");
}

void
DeviceDelegateGoogleVR::InitializeGL() {
  if (!m.gvr) {
    return;
  }
  // The GL context has been (re)created, so everything GL related in GVR must be created again.
  gvr_initialize_gl(m.gvr);
  m.glInitialized = true;
  m.maxRenderSize = gvr_get_maximum_effective_render_target_size(m.gvr);
  m.immersiveSize = m.GetRecommendedImmersiveModeSize();
  m.CreateSwapChain();
  m.InitializeControllers();
  m.sixDofHead = gvr_is_feature_supported(m.gvr, GVR_FEATURE_HEAD_POSE_6DOF);
  VRB_LOG("6DoF head tracking supported: %s", (m.sixDofHead ? "True" : "False"));
  VRB_GL_CHECK(glEnable(GL_DEPTH_TEST));
  VRB_GL_CHECK(glEnable(GL_CULL_FACE));
  m.CheckError("InitializeGL");
}

void
DeviceDelegateGoogleVR::Pause() {
  if (m.controllerContext) {
    VRB_LOG("Pause GVR controller");
    gvr_controller_pause(m.controllerContext);
  }
  if (m.gvr) {
    VRB_LOG("Pause GVR tracking");
    gvr_pause_tracking(m.gvr);
  }
  m.DisableController();
}

void
DeviceDelegateGoogleVR::Resume() {
  if (m.gvr) {
    VRB_LOG("Resume GVR tracking");
    gvr_refresh_viewer_profile(m.gvr);
    gvr_resume_tracking(m.gvr);
    m.UpdateHandedness();
  }
  if (m.controllerContext) {
    VRB_LOG("Resume GVR controller");
    gvr_controller_resume(m.controllerContext);
  }
}

DeviceDelegateGoogleVR::DeviceDelegateGoogleVR(State& aState) : m(aState) {}
DeviceDelegateGoogleVR::~DeviceDelegateGoogleVR() { m.Shutdown(); }

} // namespace crow
