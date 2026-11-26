#include "win_input.h"
#include "win_gamepad.h"

#include "win_wndproc.h"
#include <universal/assertive.h>
#include <gfx_d3d/r_dvars.h>
#include <qcommon/common.h>
#include "win_main.h"
#include <gfx_d3d/rb_backend.h>
#include "win_shared.h"
#include <client_mp/cl_input_mp.h>
#include <client/cl_keys.h>

GamePadButton buttonList[32] =
{
  (GamePadButton)GPAD_X,
  (GamePadButton)3,
  (GamePadButton)GPAD_A,
  (GamePadButton)1,
  (GamePadButton)GPAD_B,
  (GamePadButton)2,
  (GamePadButton)GPAD_Y,
  (GamePadButton)4,
  (GamePadButton)GPAD_L_TRIG,
  (GamePadButton)18,
  (GamePadButton)GPAD_R_TRIG,
  (GamePadButton)19,
  (GamePadButton)GPAD_L_SHLDR,
  (GamePadButton)5,
  (GamePadButton)GPAD_R_SHLDR,
  (GamePadButton)6,
  (GamePadButton)GPAD_START,
  (GamePadButton)14,
  (GamePadButton)GPAD_BACK,
  (GamePadButton)15,
  (GamePadButton)GPAD_L3,
  (GamePadButton)16,
  (GamePadButton)GPAD_R3,
  (GamePadButton)17,
  (GamePadButton)GPAD_UP,
  (GamePadButton)20,
  (GamePadButton)GPAD_DOWN,
  (GamePadButton)21,
  (GamePadButton)GPAD_LEFT,
  (GamePadButton)22,
  (GamePadButton)GPAD_RIGHT,
  (GamePadButton)23
};



int window_center_x;
int window_center_y;

WinMouseVars_t s_wmv;

static bool s_rawMouseReady;
static bool s_rawMouseAttempted;
static int s_rawMouseDx;
static int s_rawMouseDy;
static int s_rawMouseEvents;
static bool s_skipAfterMouseWarp;

const dvar_t *in_mouse;
//const dvar_s *gpad_present;
int in_appactive;



void __cdecl IN_StartupGamepads()
{
    GPad_InitAll();
}

void __cdecl IN_RecenterMouse()
{
    tagRECT window_rect; // [esp+0h] [ebp-10h] BYREF

    GetWindowRect(g_wv.hWnd, &window_rect);
    window_center_x = (window_rect.left + window_rect.right) / 2;
    window_center_y = (window_rect.bottom + window_rect.top) / 2;
    if ( !Sys_IsHeadless() ) // zombies: headless never moves the desktop cursor
        SetCursorPos((window_rect.left + window_rect.right) / 2, (window_rect.bottom + window_rect.top) / 2);
}

bool __cdecl IN_IsForegroundWindow()
{
    return GetForegroundWindow() == g_wv.hWnd;
}

void __cdecl IN_ActivateMouse(int force)
{
    if ( s_wmv.mouseInitialized )
    {
        if ( !r_fullscreen
            && !Assert_MyHandler("C:\\projects_pc\\cod\\codsrc\\src\\win32\\win_input.cpp", 332, 0, "%s", "r_fullscreen") )
        {
            __debugbreak();
        }
        if ( in_mouse->current.enabled )
        {
            if ( force || !s_wmv.mouseActive )
            {
                s_wmv.mouseActive = IN_IsForegroundWindow();
                if ( s_wmv.mouseActive && g_wv.hWnd )
                {
                    tagRECT rc;
                    GetClientRect(g_wv.hWnd, &rc);
                    ClientToScreen(g_wv.hWnd, (tagPOINT *)&rc.left);
                    ClientToScreen(g_wv.hWnd, (tagPOINT *)&rc.right);
                    ClipCursor(&rc);
                    SetCapture(g_wv.hWnd);
                }
            }
        }
        else
        {
            s_wmv.mouseActive = 0;
        }
    }
}

void __cdecl IN_DeactivateMouse()
{
    if ( s_wmv.mouseInitialized && s_wmv.mouseActive )
    {
        s_wmv.mouseActive = 0;
        ClipCursor(0);
        ReleaseCapture();
        IN_DeactivateWin32Mouse();
    }
}

void IN_DeactivateWin32Mouse()
{
    IN_ShowSystemCursor(1);
}

static void IN_TryRegisterRawMouse()
{
    if ( s_rawMouseReady || s_rawMouseAttempted || !g_wv.hWnd )
        return;
    s_rawMouseAttempted = true;

    RAWINPUTDEVICE rid;
    rid.usUsagePage = 0x01; // generic desktop
    rid.usUsage = 0x02;     // mouse
    rid.dwFlags = RIDEV_INPUTSINK;
    rid.hwndTarget = g_wv.hWnd;
    s_rawMouseReady = RegisterRawInputDevices(&rid, 1, sizeof(rid)) != 0;
    if ( !s_rawMouseReady )
        Com_Printf(16, "Raw mouse input unavailable (error %lu); using cursor deltas.\n", GetLastError());
}

void __cdecl IN_StartupMouse()
{
    s_wmv.mouseInitialized = 0;
    if ( in_mouse->current.enabled )
    {
        s_wmv.mouseInitialized = 1;
    }
    else
    {
        Com_Printf(16, "Mouse control not active.\n");
    }
}

void __cdecl IN_MouseEvent(int mstate)
{
    int diff; // [esp+0h] [ebp-8h]
    int button; // [esp+4h] [ebp-4h]

    if ( s_wmv.mouseInitialized )
    {
        diff = s_wmv.oldButtonState ^ mstate;
        if ( s_wmv.oldButtonState != mstate )
        {
            //BLOPS_NULLSUB();
            for ( button = 0; button < 5; ++button )
            {
                if ( (diff & (1 << button)) != 0 )
                    Sys_QueEvent(g_msgTime, SE_KEY, button + 200, (mstate & (1 << button)) != 0, 0, 0);
            }
            s_wmv.oldButtonState = mstate;
        }
    }
}

bool IN_HandleRawInput(LPARAM lParam)
{
    if ( !s_rawMouseReady || !lParam )
        return false;

    RAWINPUT raw;
    UINT size = sizeof(raw);
    if ( GetRawInputData((HRAWINPUT)lParam, RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) == (UINT)-1 )
        return false;
    if ( raw.header.dwType != RIM_TYPEMOUSE )
        return false;

    const RAWMOUSE &mouse = raw.data.mouse;
    if ( ++s_rawMouseEvents == 1 )
        Com_Printf(16, "bo1_rawmouse: first event flags=%x dx=%d dy=%d\n",
                   mouse.usFlags, mouse.lLastX, mouse.lLastY);
    if ( (mouse.usFlags & MOUSE_MOVE_ABSOLUTE) == 0 )
    {
        s_rawMouseDx += mouse.lLastX;
        s_rawMouseDy += mouse.lLastY;
    }
    return true;
}

void __cdecl IN_SetCursorPos(unsigned int x, unsigned int y)
{
    tagPOINT curPos; // [esp+0h] [ebp-8h] BYREF

    //curPos = (tagPOINT)__PAIR64__(y, x);
    curPos.x = x;
    curPos.y = y;
    ClientToScreen(g_wv.hWnd, &curPos);
    if ( !Sys_IsHeadless() ) // zombies: headless never moves the desktop cursor
        SetCursorPos(curPos.x, curPos.y);
    s_wmv.oldPos = curPos;
}

void __cdecl IN_ShowSystemCursor(bool show)
{
    int actualShow; // [esp+0h] [ebp-8h]
    int desiredShow; // [esp+4h] [ebp-4h]

    g_showCursor = show;
    desiredShow = show - 1;
    for ( actualShow = ShowCursor(show); actualShow != desiredShow; actualShow = ShowCursor(actualShow < desiredShow) )
        ;
}

void __cdecl IN_Startup()
{
    IN_StartupMouse();
    IN_StartupGamepads();
    Dvar_ClearModified(in_mouse);
}

void __cdecl IN_Shutdown()
{
    IN_DeactivateMouse();
}

void __cdecl IN_Init()
{
    in_mouse = _Dvar_RegisterBool("in_mouse", 1, 0x21u, "Initialize the mouse drivers");
    IN_Startup();
}

void __cdecl IN_Activate(int active)
{
    in_appactive = active;
    if ( active )
        IN_ActivateMouse(1);
    else
        IN_DeactivateMouse();
}

void __cdecl IN_Frame()
{
    if ( Dvar_GetBool("ClickToContinue") )
        PostMessageA(g_wv.hWnd, 0x201u, 1u, 0);
    if ( Sys_IsHeadless() ) // zombies: a headless client never reads the user's mouse or gamepads, nor moves the cursor
    {
        CL_SP_HeadlessMouseTest(); // p1 c30 TEST SWITCH bo1_mousetest: scripted mouse deltas only
        return;
    }
    if ( s_wmv.mouseInitialized )
    {
        IN_TryRegisterRawMouse();
        if ( in_appactive )
        {
            IN_ActivateMouse(0);
            IN_MouseMove();
            if ( IN_IsForegroundWindow() )
                IN_GamepadsMove();
        }
        else
        {
            IN_DeactivateMouse();
        }
    }
}

void IN_GamepadsMove()
{
    int ry; // [esp+0h] [ebp-2Ch]
    unsigned int butIndex; // [esp+4h] [ebp-28h]
    int controllerIndex; // [esp+8h] [ebp-24h]
    int rightTrig; // [esp+Ch] [ebp-20h]
    int lx; // [esp+14h] [ebp-18h]
    char gpadPresent; // [esp+1Bh] [ebp-11h]
    DWORD time; // [esp+1Ch] [ebp-10h]
    int rx; // [esp+20h] [ebp-Ch]
    int leftTrig; // [esp+24h] [ebp-8h]
    int ly; // [esp+28h] [ebp-4h]

    gpadPresent = 0;
    GPad_UpdateAll();
    time = Sys_Milliseconds();
    for (controllerIndex = 0; controllerIndex < 1; ++controllerIndex)
    {
        if (GPad_IsActive(controllerIndex))
        {
            gpadPresent = 1;
            lx = (int)(GPad_GetStick(controllerIndex, GPAD_LX) * 65535.0);
            ly = (int)(GPad_GetStick(controllerIndex, GPAD_LY) * 65535.0);
            rx = (int)(GPad_GetStick(controllerIndex, GPAD_RX) * 65535.0);
            ry = (int)(GPad_GetStick(controllerIndex, GPAD_RY) * 65535.0);
            leftTrig = (int)(GPad_GetButton(controllerIndex, GPAD_L_TRIG) * 65535.0);
            rightTrig = (int)(GPad_GetButton(controllerIndex, GPAD_R_TRIG) * 65535.0);
            // Right stick turns the view/cursor while a menu is focused; the
            // front-end 3D menus take this through CL_MouseEvent's mouse path.
            if ( Key_IsCatcherActive(0, 0x10) )
            {
                int menuDx = 0, menuDy = 0;
                // The front-end camera has a much smaller travel range than the
                // in-game view; a large delta walks it into the character.
                if ( rx > 12000 )
                    menuDx = rx / 32768;
                else if ( rx < -12000 )
                    menuDx = rx / 32768;
                if ( ry > 12000 )
                    menuDy = -(ry / 32768);
                else if ( ry < -12000 )
                    menuDy = -(ry / 32768);
                if ( menuDx || menuDy )
                    CL_MouseEvent(0, 0, menuDx, menuDy);
            }
            CL_GamepadEvent(controllerIndex, 0, rx);
            CL_GamepadEvent(controllerIndex, 1u, ry);
            CL_GamepadEvent(controllerIndex, 2u, lx);
            CL_GamepadEvent(controllerIndex, 3u, ly);
            CL_GamepadEvent(controllerIndex, 5u, leftTrig);
            CL_GamepadEvent(controllerIndex, 4u, rightTrig);
            for (butIndex = 0; butIndex < 0x10; ++butIndex)
            {
                if (GPad_IsButtonPressed(controllerIndex, buttonList[2 * butIndex]))
                {
                    CL_GamepadButtonEventForPort(controllerIndex, buttonList[2 * butIndex + 1], 1, time, buttonList[2 * butIndex]);
                }
                else if (GPad_ButtonRequiresUpdates(controllerIndex, buttonList[2 * butIndex]))
                {
                    CL_GamepadButtonEventForPort(controllerIndex, buttonList[2 * butIndex + 1], 2, time, buttonList[2 * butIndex]);
                }
                else if (GPad_IsButtonReleased(controllerIndex, buttonList[2 * butIndex]))
                {
                    CL_GamepadButtonEventForPort(controllerIndex, buttonList[2 * butIndex + 1], 0, time, buttonList[2 * butIndex]);
                }
            }
        }
    }
    if (gpad_present && gpad_present->current.color[0] != gpadPresent)
        Dvar_SetBool((dvar_s*)gpad_present, gpadPresent);
}

void IN_MouseMove()
{
    int v0; // [esp+0h] [ebp-10h]
    tagPOINT curPos; // [esp+4h] [ebp-Ch] BYREF
    int dy; // [esp+Ch] [ebp-4h]

    if ( !s_wmv.mouseInitialized
        && !Assert_MyHandler(
                    "C:\\projects_pc\\cod\\codsrc\\src\\win32\\win_input.cpp",
                    475,
                    0,
                    "%s",
                    "s_wmv.mouseInitialized") )
    {
        __debugbreak();
    }
    if ( !r_fullscreen
        && !Assert_MyHandler("C:\\projects_pc\\cod\\codsrc\\src\\win32\\win_input.cpp", 476, 0, "%s", "r_fullscreen") )
    {
        __debugbreak();
    }
    if ( IN_IsForegroundWindow() )
    {
        GetCursorPos(&curPos);
        if ( r_fullscreen->current.enabled )
            IN_ClampMouseMove(&curPos);
        v0 = curPos.x - s_wmv.oldPos.x;
        dy = curPos.y - s_wmv.oldPos.y;
        if ( s_skipAfterMouseWarp )
        {
            // Xwayland can deliver one more cursor sample from before SetCursorPos.
            // Drop it or the camera jumps back in the previous direction.
            v0 = 0;
            dy = 0;
            s_skipAfterMouseWarp = false;
        }
        s_wmv.oldPos = curPos;
        ScreenToClient(g_wv.hWnd, &curPos);
        if ( s_rawMouseReady && s_rawMouseEvents > 0 )
        {
            // Relative raw input avoids the SetCursorPos recenter race under
            // Wine/XWayland. Menus still receive the real client cursor above.
            const int rawDx = s_rawMouseDx;
            const int rawDy = s_rawMouseDy;
            s_rawMouseDx = 0;
            s_rawMouseDy = 0;
            if ( rawDx || rawDy )
                CL_MouseEvent(curPos.x, curPos.y, rawDx, rawDy);
            return;
        }
        g_wv.recenterMouse = CL_MouseEvent(curPos.x, curPos.y, v0, dy);
        if ( g_wv.recenterMouse && (v0 || dy) )
        {
            IN_RecenterMouse();
            GetCursorPos(&s_wmv.oldPos);
            s_skipAfterMouseWarp = true;
        }
    }
}

void __cdecl IN_ClampMouseMove(tagPOINT *curPos)
{
    bool isClamped; // [esp+3h] [ebp-11h]
    tagRECT rc; // [esp+4h] [ebp-10h] BYREF

    GetWindowRect(g_wv.hWnd, &rc);
    isClamped = 0;
    if ( curPos->x >= rc.left )
    {
        if ( curPos->x >= rc.right )
        {
            curPos->x = rc.right - 1;
            isClamped = 1;
        }
    }
    else
    {
        curPos->x = rc.left;
        isClamped = 1;
    }
    if ( curPos->y >= rc.top )
    {
        if ( curPos->y >= rc.bottom )
        {
            curPos->y = rc.bottom - 1;
            isClamped = 1;
        }
    }
    else
    {
        curPos->y = rc.top;
        isClamped = 1;
    }
    if ( isClamped )
        SetCursorPos(curPos->x, curPos->y);
}

