#pragma once

#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>

#define NOMINMAX
#include <windows.h>
#include <assert.h>
#include <functional>

#include <list>
#include <vector>
#include <algorithm>
#include <string>

#include <d3d11.h>
#pragma comment (lib, "d3d11.lib")

#include <DirectXMath.h>
using namespace DirectX;

#include "DirectXTex/DirectXTex.h"

#if _DEBUG
#pragma comment(lib, "DirectXTex\\DirectXTex_Debug.lib")
#else
#pragma comment(lib, "DirectXTex\\DirectXTex_Release.lib")
#endif

#include "framework/Vector3.h"

#pragma comment (lib, "winmm.lib")


// The startup mode determines the size of the back buffer and all scene targets. 担当:ozawa souma  日付:2026/12/01
int renderWidth();
int renderHeight();


HWND GetWindow();

void Invoke(std::function<void()> Function, int Time);

