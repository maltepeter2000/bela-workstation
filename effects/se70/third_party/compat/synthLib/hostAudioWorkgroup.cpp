// bela-workstation, se70~: stands in for Gearmulator's synthLib/hostAudioWorkgroup.cpp. The original asks CoreAudio
// for the host's IO workgroup (plugin hosts on macOS); zig has no CoreAudio headers, and Pd is no plugin host: the
// emulation threads run without a workgroup, as on Linux.
#include "synthLib/hostAudioWorkgroup.h"

namespace synthLib
{
	void updateHostAudioWorkgroup() {}
}
