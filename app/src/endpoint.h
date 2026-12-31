// Finds the board among the sound devices of Windows.
#pragma once
#include <windows.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>

// flow: eCapture = microphone, eRender = speaker. Empty if the board is not connected.
// COM must be initialized on the calling thread.
Microsoft::WRL::ComPtr<IMMDevice> findBoardEndpoint(EDataFlow flow);
