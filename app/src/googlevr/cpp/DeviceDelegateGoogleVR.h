/* -*- Mode: C++; tab-width: 20; indent-tabs-mode: nil; c-basic-offset: 2 -*-
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#ifndef DEVICE_DELEGATE_GOOGLE_VR_DOT_H
#define DEVICE_DELEGATE_GOOGLE_VR_DOT_H

#include "vrb/Forward.h"
#include "vrb/MacroUtils.h"
#include "DeviceDelegate.h"
#include <memory>

namespace crow {

class DeviceDelegateGoogleVR;
typedef std::shared_ptr<DeviceDelegateGoogleVR> DeviceDelegateGoogleVRPtr;

class DeviceDelegateGoogleVR : public DeviceDelegate {
public:
  // aGVRContext is the native gvr_context owned by the Java GvrLayout/GvrApi.
  static DeviceDelegateGoogleVRPtr Create(vrb::RenderContextPtr& aContext, void* aGVRContext);
  // DeviceDelegate interface
  device::DeviceType GetDeviceType() override;
  void SetRenderMode(const device::RenderMode aMode) override;
  device::RenderMode GetRenderMode() override;
  void RegisterImmersiveDisplay(ImmersiveDisplayPtr aDisplay) override;
  void SetImmersiveSize(const uint32_t aEyeWidth, const uint32_t aEyeHeight) override;
  void SetImmersiveResolutionScale(const int aPercent) override;
  GestureDelegateConstPtr GetGestureDelegate() override;
  vrb::CameraPtr GetCamera(const device::Eye aWhich) override;
  const vrb::Matrix& GetHeadTransform() const override;
  const vrb::Matrix& GetReorientTransform() const override;
  void SetReorientTransform(const vrb::Matrix& aMatrix) override;
  void Reorient(const vrb::Matrix&, ReorientMode) override;
  void SetClearColor(const vrb::Color& aColor) override;
  void SetClipPlanes(const float aNear, const float aFar) override;
  void SetControllerDelegate(ControllerDelegatePtr& aController) override;
  void ReleaseControllerDelegate() override;
  int32_t GetControllerModelCount() const override;
  const std::string GetControllerModelName(const int32_t aModelIndex) const override;
  void ProcessEvents() override;
  bool SupportsFramePrediction(FramePrediction aPrediction) const override;
  void StartFrame(const FramePrediction aPrediction) override;
  void BindEye(const device::Eye aWhich) override;
  void EndFrame(const FrameEndMode aMode) override;
  void SetHitDistance(const float aDistance) override;
  // DeviceDelegateGoogleVR interface
  // Must be called on the GL thread with the GL context current.
  void InitializeGL();
  void Pause();
  void Resume();
protected:
  struct State;
  DeviceDelegateGoogleVR(State& aState);
  virtual ~DeviceDelegateGoogleVR();
private:
  State& m;
  VRB_NO_DEFAULTS(DeviceDelegateGoogleVR)
};

} // namespace crow
#endif // DEVICE_DELEGATE_GOOGLE_VR_DOT_H
