#include "microphone_mac.hpp"

#import <AVFoundation/AVFoundation.h>

namespace app
{
MicrophonePermission microphonePermission()
{
  switch([AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio])
  {
    case AVAuthorizationStatusNotDetermined: return MicrophonePermission::Undetermined;
    case AVAuthorizationStatusAuthorized: return MicrophonePermission::Granted;
    default: return MicrophonePermission::Denied;
  }
}

void requestMicrophonePermission(std::function<void(bool)> completed)
{
  [AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio completionHandler:^(BOOL granted) {
    dispatch_async(dispatch_get_main_queue(), ^{
      completed(granted);
    });
  }];
}
}
