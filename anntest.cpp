#include <windows.h>
static LRESULT CALLBACK P(HWND h,UINT m,WPARAM w,LPARAM l){
 if(m==WM_PAINT){PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);RECT rc;GetClientRect(h,&rc);
  HBRUSH b=CreateSolidBrush(RGB(32,34,41));FillRect(dc,&rc,b);DeleteObject(b);
  SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(230,232,238));
  RECT t={20,20,600,60};DrawTextW(dc,L"更新公告 TEST",-1,&t,DT_LEFT|DT_TOP|DT_SINGLELINE);
  EndPaint(h,&ps);return 0;}
 return DefWindowProcW(h,m,w,l);}
int WINAPI wWinMain(HINSTANCE i,HINSTANCE,LPWSTR,int){
 WNDCLASSW c={0};c.lpfnWndProc=P;c.hInstance=i;c.lpszClassName=L"AnnTest";c.hCursor=LoadCursorW(0,IDC_ARROW);RegisterClassW(&c);
 HWND h=CreateWindowExW(0,L"AnnTest",L"test",WS_POPUP|WS_VISIBLE,100,100,640,360,0,0,i,0);
 MSG msg;while(GetMessageW(&msg,0,0,0)){TranslateMessage(&msg);DispatchMessageW(&msg);}return 0;}
