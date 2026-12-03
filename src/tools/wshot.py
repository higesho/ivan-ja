# ウインドウ名でウインドウを探して撮る・操作する（前面のウインドウに頼らない）
import ctypes, ctypes.wintypes as W, sys
u=ctypes.windll.user32; g=ctypes.windll.gdi32
u.SetProcessDPIAware()
def find(title):
    res=[]
    @ctypes.WINFUNCTYPE(ctypes.c_bool, W.HWND, W.LPARAM)
    def cb(h,l):
        n=u.GetWindowTextLengthW(h); b=ctypes.create_unicode_buffer(n+1); u.GetWindowTextW(h,b,n+1)
        if b.value==title: res.append(h)
        return True
    u.EnumWindows(cb,0); return res[0] if res else None
def shot(title,out):
    h=find(title); assert h, "no window"
    r=W.RECT(); u.GetClientRect(h,ctypes.byref(r)); w,hh=r.right,r.bottom
    dc=u.GetDC(h); mdc=g.CreateCompatibleDC(dc); bm=g.CreateCompatibleBitmap(dc,w,hh); g.SelectObject(mdc,bm)
    u.PrintWindow(h,mdc,3)
    class BI(ctypes.Structure): _fields_=[('a',ctypes.c_uint32),('w',ctypes.c_int32),('h',ctypes.c_int32),('p',ctypes.c_uint16),('b',ctypes.c_uint16),('c',ctypes.c_uint32),('s',ctypes.c_uint32),('x',ctypes.c_int32),('y',ctypes.c_int32),('u',ctypes.c_uint32),('i',ctypes.c_uint32)]
    bi=BI(40,w,-hh,1,32,0,0,0,0,0,0); buf=ctypes.create_string_buffer(w*hh*4)
    g.GetDIBits(mdc,bm,0,hh,buf,ctypes.byref(bi),0)
    from PIL import Image
    Image.frombuffer('RGBA',(w,hh),buf.raw,'raw','BGRA',0,1).convert('RGB').save(out)
    g.DeleteObject(bm); g.DeleteDC(mdc); u.ReleaseDC(h,dc); print(out,w,hh)
def click(title,x,y):
    h=find(title); l=(y<<16)|x
    u.PostMessageW(h,0x200,0,l); u.PostMessageW(h,0x201,1,l); u.PostMessageW(h,0x202,0,l)
if __name__=="__main__":
    c=sys.argv[1]
    if c=="shot": shot(sys.argv[2],sys.argv[3])
    elif c=="click": click(sys.argv[2],int(sys.argv[3]),int(sys.argv[4]))
    elif c=="list":
        @ctypes.WINFUNCTYPE(ctypes.c_bool, W.HWND, W.LPARAM)
        def cb(h,l):
            n=u.GetWindowTextLengthW(h); b=ctypes.create_unicode_buffer(n+1); u.GetWindowTextW(h,b,n+1)
            pid=W.DWORD(); u.GetWindowThreadProcessId(h,ctypes.byref(pid))
            if b.value and u.IsWindowVisible(h): print(pid.value,b.value)
            return True
        u.EnumWindows(cb,0)
