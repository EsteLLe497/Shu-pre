

#include "framework/main.h"
#include "framework/manager.h"
#include "framework/input.h"
#include "editor/ToonPanel.h"
#include "editor/SceneEditor.h"
#include <chrono>
#include <shellapi.h>
#include <cstdio>
#include <string>
#pragma comment(lib, "shell32.lib")


const char* CLASS_NAME = "AppClass";
const char* WINDOW_NAME = "DX11ゲーム";


LRESULT CALLBACK WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);


namespace
{
    int frameWidth = 1280;
    int frameHeight = 720;
}

int renderWidth() { return frameWidth; }
int renderHeight() { return frameHeight; }

HWND g_Window;

HWND GetWindow()
{
	return g_Window;
}


int APIENTRY WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow)
{
    // Choose the render size before creating the window or allocating GPU targets. 担当:ozawa souma  日付:2026/12/01
    SetProcessDPIAware();
    int argumentCount = 0;
    wchar_t** arguments = CommandLineToArgvW(GetCommandLineW(), &argumentCount);
    bool previewMode = false, graphicsLab = false, use720p = false, use1080p = false;
    if (arguments)
    {
        for (int i = 1; i < argumentCount; ++i)
        {
            previewMode = previewMode || wcscmp(arguments[i], L"--preview") == 0;
            graphicsLab = graphicsLab || wcscmp(arguments[i], L"--graphics-lab") == 0;
            use720p = use720p || wcscmp(arguments[i], L"--720p") == 0;
            use1080p = use1080p || wcscmp(arguments[i], L"--1080p") == 0;
        }
        LocalFree(arguments);
    }
    if (!use720p && (use1080p || (!previewMode && !graphicsLab)))
    {
        frameWidth = 1920;
        frameHeight = 1080;
    }


	WNDCLASSEX wcex;
	{
		wcex.cbSize = sizeof(WNDCLASSEX);
		wcex.style = 0;
		wcex.lpfnWndProc = WndProc;
		wcex.cbClsExtra = 0;
		wcex.cbWndExtra = 0;
		wcex.hInstance = hInstance;
		wcex.hIcon = nullptr;
		wcex.hCursor = LoadCursor(nullptr, IDC_ARROW);
		wcex.hbrBackground = nullptr;
		wcex.lpszMenuName = nullptr;
		wcex.lpszClassName = CLASS_NAME;
		wcex.hIconSm = nullptr;

		RegisterClassEx(&wcex);


        RECT chrome{};
        AdjustWindowRect(&chrome, WS_OVERLAPPEDWINDOW, FALSE);
        const int chromeWidth = chrome.right - chrome.left;
        const int chromeHeight = chrome.bottom - chrome.top;
        int clientWidth = renderWidth(), clientHeight = renderHeight();
        MONITORINFO monitor{sizeof(MONITORINFO)};
        if (GetMonitorInfo(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), &monitor))
        {
            const int maxWidth = monitor.rcWork.right - monitor.rcWork.left - chromeWidth;
            const int maxHeight = monitor.rcWork.bottom - monitor.rcWork.top - chromeHeight;
            if (maxWidth > 0 && maxHeight > 0)
            {
                // Window size does not change the native rendering resolution.
                const int unit = std::min({clientWidth / 16, maxWidth / 16, maxHeight / 9});
                if (unit > 0)
                {
                    clientWidth = 16 * unit;
                    clientHeight = 9 * unit;
                }
            }
        }
        RECT rc{0, 0, clientWidth + chromeWidth, clientHeight + chromeHeight};

		g_Window = CreateWindowEx(0, CLASS_NAME, WINDOW_NAME, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
			rc.right - rc.left, rc.bottom - rc.top, nullptr, nullptr, hInstance, nullptr);
	}

	CoInitializeEx(nullptr, COINITBASE_MULTITHREADED);


    // 直接 EXE を起動した場合も、初期化より先に素材の場所を合わせる。
    if (GetFileAttributesW(L"asset") == INVALID_FILE_ATTRIBUTES
        || GetFileAttributesW(L"shader") == INVALID_FILE_ATTRIBUTES)
    {
        wchar_t executable[MAX_PATH]{};
        const DWORD length = GetModuleFileNameW(nullptr, executable, MAX_PATH);
        if (length > 0 && length < MAX_PATH)
        {
            std::wstring directory(executable);
            for (int level = 0; level < 3; ++level)
            {
                const auto separator = directory.find_last_of(L"\\/");
                if (separator == std::wstring::npos) break;
                directory.resize(separator);
                if (GetFileAttributesW((directory + L"/asset").c_str()) != INVALID_FILE_ATTRIBUTES
                    && GetFileAttributesW((directory + L"/shader").c_str()) != INVALID_FILE_ATTRIBUTES)
                {
                    SetCurrentDirectoryW(directory.c_str());
                    break;
                }
            }
        }
    }

    if (!previewMode && !graphicsLab) SceneEditor::useRuralMap();
    Manager::Init(previewMode, graphicsLab);

    const char* windowTitle = graphicsLab ? "GM31 Graphics Lab" : (previewMode ? "GM31 Asset Preview" : "Shu-pre - Summer Countryside");
    SetWindowTextA(g_Window, windowTitle);



	ShowWindow(g_Window, nCmdShow);
	UpdateWindow(g_Window);




    using FrameClock = std::chrono::steady_clock;
    constexpr auto toolsFrameInterval = std::chrono::milliseconds(16);
    const bool toolMode = previewMode || graphicsLab;
    if (toolMode) timeBeginPeriod(1);
    auto previousFrame = FrameClock::now();

#ifdef _DEBUG
    constexpr double fpsIntervalSeconds = 0.5;
    auto fpsStart = previousFrame;
    unsigned int frameCount = 0;
#endif

    MSG msg{};
    for (;;)
    {
        // Drain raw input before updating gameplay or waiting for the next tool frame.
        while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT) break;
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        if (msg.message == WM_QUIT) break;

        if (IsIconic(g_Window))
        {
            // A minimized game has no usable presentation deadline. Resume on a window message.
            WaitMessage();
            previousFrame = FrameClock::now();
#ifdef _DEBUG
            fpsStart = previousFrame;
            frameCount = 0;
#endif
            continue;
        }

        const auto now = FrameClock::now();
        const auto elapsed = now - previousFrame;
        if (toolMode && elapsed < toolsFrameInterval)
        {
            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(toolsFrameInterval - elapsed) + std::chrono::milliseconds(1);
            MsgWaitForMultipleObjectsEx(0, nullptr, static_cast<DWORD>(remaining.count()), QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            continue;
        }

        // The rural map waits in Present. A second timer gate can miss the next VSync slot. 担当:ozawa souma  日付:2026/12/01
        previousFrame = now;
        Manager::Update(std::chrono::duration<float>(elapsed).count());
        Manager::Draw();

#ifdef _DEBUG
        ++frameCount;
        const auto presented = FrameClock::now();
        const double sampleSeconds = std::chrono::duration<double>(presented - fpsStart).count();
        if (sampleSeconds >= fpsIntervalSeconds)
        {
            char title[128];
            std::snprintf(title, sizeof(title), "%s | %.1f FPS", windowTitle, frameCount / sampleSeconds);
            SetWindowTextA(g_Window, title);
            frameCount = 0;
            fpsStart = presented;
        }
#endif
    }
    if (toolMode) timeEndPeriod(1);


	UnregisterClass(CLASS_NAME, wcex.hInstance);

	Manager::Uninit();

	CoUninitialize();

	return (int)msg.wParam;
}




LRESULT CALLBACK WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{

    if (const LRESULT handled = ToonPanel::handleMessage(hWnd, uMsg, wParam, lParam))
        return handled;

    if (Manager::isLoading() && uMsg != WM_DESTROY)
        return DefWindowProc(hWnd, uMsg, wParam, lParam);

    switch (uMsg)
    {
    case WM_SETFOCUS:
        Input::SetMouseCapture(!ToonPanel::isOpen());
        return 0;

    case WM_KILLFOCUS:
        Input::SetMouseCapture(false);
        return 0;

    case WM_ENTERSIZEMOVE:
        Input::SetMouseCapture(false);
        break;

    case WM_EXITSIZEMOVE:
        if (GetFocus() == hWnd && !ToonPanel::isOpen()) Input::SetMouseCapture(true);
        break;

    case WM_MOVE:
        Input::RefreshMouseClip();
        break;

    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED) Input::SetMouseCapture(false);
        else Input::RefreshMouseClip();
        break;

    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT && Input::IsMouseCaptured())
        {
            SetCursor(nullptr);
            return TRUE;
        }
        break;

    case WM_MOUSEMOVE:
        Input::OnMouseMove(lParam);
        break;

    case WM_MOUSEWHEEL:
        Input::OnMouseWheel(wParam);
        break;

    case WM_INPUT:
        Input::OnRawInput(lParam);
        break;

    case WM_DESTROY:
        Input::SetMouseCapture(false);
        PostQuitMessage(0);
        break;

    case WM_LBUTTONDOWN:
        if (!ToonPanel::isOpen() && GetFocus() == hWnd)
            Input::OnLeftClick();
        break;

    case WM_KEYDOWN:
        if (!ToonPanel::isOpen() && wParam == 'J' && !(lParam & (1LL << 30))) Input::OnAttackPress();
        break;

    default:
        break;
    }
	return DefWindowProc(hWnd, uMsg, wParam, lParam);
}

