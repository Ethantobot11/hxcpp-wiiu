#ifdef HXCPP_DLL_IMPORT

   extern "C" EXPORT_EXTRA void __main__()
   {
     __boot_all();
     __hxcpp_main();
   }

#elif defined(HX_ANDROID) && !defined(HXCPP_EXE_LINK)

   // Java Main....
   #include <jni.h>
   #include <hx/Thread.h>
   #include <android/log.h>

   extern "C" EXPORT_EXTRA void hxcpp_main()
   {
      HX_TOP_OF_STACK
      try
      {
         hx::Boot();
         __boot_all();
         __hxcpp_main();
      }
      catch (Dynamic e)
      {
         __hx_dump_stack();
         __android_log_print(ANDROID_LOG_ERROR, "Exception", "%s", e==null() ? "null" : e->toString().__CStr());
      }
      hx::SetTopOfStack((int *)0,true);
   }

   extern "C" EXPORT_EXTRA JNIEXPORT void JNICALL Java_org_haxe_HXCPP_main(JNIEnv * env)
   {
      hxcpp_main();
   }

#elif defined(HX_WINRT) && defined(__cplusplus_winrt)

   #include <Roapi.h>
   [ Platform::MTAThread ]
   int main(Platform::Array<Platform::String^>^)
   {
      HX_TOP_OF_STACK
      RoInitialize(RO_INIT_MULTITHREADED);
      hx::Boot();
      try
      {
         __boot_all();
         __hxcpp_main();
      }
      catch (Dynamic e)
      {
         __hx_dump_stack();
         return -1;
      }
      return 0;
   }

#else

   #if defined(HX_WIN_MAIN) && !defined(_WINDOWS_)
   #ifndef HINSTANCE
   #define HINSTANCE void*
   #endif
   #ifndef LPSTR
   #define LPSTR char*
   #endif
   extern "C" int __stdcall MessageBoxA(void *,const char *,const char *,int);
   #endif

   #if defined(__WIIU__) && defined(HXCPP_WIIU_CONSOLE)
   // On-screen console variant: every marker is drawn on the TV with wut's
   // WHBLogConsole, so a hang or a crash leaves the last reached step visible.
   #include <whb/proc.h>
   #include <whb/gfx.h>
   #include <whb/log.h>
   #include <whb/log_console.h>
   static void g2x_native_log(const char *inMessage)
   {
      WHBLogPrint(inMessage);
      WHBLogConsoleDraw();
   }
   #define G2X_LOG(msg) g2x_native_log(msg)
   // The wut console draws with OSScreen, not GX2: do not init GX2 here or
   // WHBLogConsoleInit hangs waiting on the GX2 scan buffers.
   static bool g2x_early_ready = false;
   // __do_global_ctors_aux walks the ctor list backwards from __CTOR_END__,
   // and the linker script puts .ctors.* last - so a .ctors.65535 entry is
   // executed before every other static constructor. If a later one hangs
   // we still see "crt: console ready" on screen.
   static void g2x_early_console()
   {
      WHBProcInit();
      WHBLogConsoleInit();
      g2x_early_ready = true;
      WHBLogPrint("crt: console ready");
      WHBLogConsoleDraw();
   }
   __attribute__((section(".ctors.65535"), used)) static void (*g2x_early_console_ptr)() = g2x_early_console;
   #define G2X_WIIU_EARLY_INIT() do { if (!g2x_early_ready) { WHBProcInit(); WHBLogConsoleInit(); g2x_early_ready = true; } } while(0)
   #define G2X_WIIU_EARLY_STOP() do { WHBLogConsoleFree(); WHBProcShutdown(); } while(0)
   #elif defined(__WIIU__)
   #include <stdio.h>
   #include <sys/stat.h>
   #ifdef HXCPP_WIIU_UDP_LOG
   #include <whb/log.h>
   #include <whb/log_udp.h>
   #endif
   static void g2x_native_log(const char *inMessage)
   {
      // UDP first: it still gets out if the SD card access hangs.
      #ifdef HXCPP_WIIU_UDP_LOG
      WHBLogPrint(inMessage);
      #endif
      mkdir("fs:/vol/external01/DELTASHIT", 0777);
      mkdir("fs:/vol/external01/DELTASHIT/Logs", 0777);
      const char *paths[] = {
         "fs:/vol/external01/DELTASHIT/Logs/G2X_native.log",
         "fs:/vol/external01/G2X_native.log",
         "fs:/vol/save/G2X_native.log"
      };
      for (int i = 0; i < 3; i++)
      {
         FILE *f = fopen(paths[i], "a");
         if (f)
         {
            fprintf(f, "%s\n", inMessage);
            fclose(f);
            break;
         }
      }
   }
   #define G2X_LOG(msg) g2x_native_log(msg)
   #ifdef HXCPP_WIIU_UDP_LOG
   static bool g2x_early_ready = false;
   // __do_global_ctors_aux walks the ctor list backwards from __CTOR_END__,
   // and the linker script puts .ctors.* last - so a .ctors.65535 entry is
   // executed before every other static constructor. If a later one hangs
   // we still receive "crt: udp ready" on the PC.
   static void g2x_early_udp()
   {
      WHBLogUdpInit();
      g2x_early_ready = true;
      WHBLogPrint("crt: udp ready");
   }
   #ifndef HXCPP_WIIU_NO_EARLY_CTOR
   __attribute__((section(".ctors.65535"), used)) static void (*g2x_early_udp_ptr)() = g2x_early_udp;
   #endif
   #define G2X_WIIU_EARLY_INIT() do { if (!g2x_early_ready) { WHBLogUdpInit(); g2x_early_ready = true; } } while(0)
   #else
   #define G2X_WIIU_EARLY_INIT()
   #endif
   #define G2X_WIIU_EARLY_STOP()
   #else
   #define G2X_LOG(msg)
   #define G2X_WIIU_EARLY_INIT()
   #define G2X_WIIU_EARLY_STOP()
   #endif

   #if defined(__WIIU__)
   // __eabi sets up the SDA bases then calls __init. wut's CRT runs the
   // constructor table BACKWARDS (__do_global_ctors_aux walks down from
   // __CTOR_END__), which inverts the link order hxcpp's static objects
   // expect - eg the GC roots set is used before it is constructed.
   // Wrapping __init runs the table forwards, in normal link order, and
   // logs every constructor so a hang can be pinned to one entry.
   #include <stdio.h>
   typedef void (*__g2x_init_fn)();
   extern __g2x_init_fn __init_array_start[];
   extern __g2x_init_fn __init_array_end[];
   extern "C" void __wrap___init()
   {
      G2X_WIIU_EARLY_INIT();
      G2X_LOG("crt: static init enter");
      int index = 0;
      for (__g2x_init_fn *f = __init_array_start; f != __init_array_end; ++f, ++index)
      {
         // Skip markers (0 / -1) and anything that is not in the code region.
         size_t addr = (size_t)(*f);
         if (addr < 0x02000000 || addr >= 0x10000000)
            continue;
         char buf[64];
         sprintf(buf, "crt: ctor %d @ %08x", index, (unsigned)addr);
         G2X_LOG(buf);
         // Also to OSReport (visible in Cemu's stderr) for local debugging.
         printf("%s\n", buf);
         fflush(stdout);
         (*f)();
      }
      G2X_LOG("crt: static init done");
   }
   #endif


   #if defined(TIZEN)
   extern "C" EXPORT_EXTRA int OspMain (int argc, char* pArgv[])
   {
   #elif defined(HX_WIN_MAIN)
   int __stdcall WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow)
   {
   #else

   extern int _hxcpp_argc;
   extern char **_hxcpp_argv;
   int main(int argc,char **argv)
   {
      _hxcpp_argc = argc;
      _hxcpp_argv = argv;
   #endif
      HX_TOP_OF_STACK
      G2X_WIIU_EARLY_INIT();
      G2X_LOG("main: enter");
      hx::Boot();
      G2X_LOG("main: hx::Boot done");
      try
      {
         __boot_all();
         G2X_LOG("main: __boot_all done");
         __hxcpp_main();
         G2X_LOG("main: __hxcpp_main done");
      }
      catch (Dynamic e)
      {
          G2X_LOG("main: exception caught");
          auto customStack = e->__Field(HX_CSTRING("_hx_customStack"), HX_PROP_DYNAMIC).asString();
          if (::hx::IsNotNull(customStack))
          {
              printf("%s\n", customStack.utf8_str());
          }
          else
          {
              __hx_dump_stack();
          }

#ifdef HX_WIN_MAIN
          MessageBoxA(0, e == null() ? "null" : e->toString().__CStr(), "Error", 0);
#else
          printf("Error : %s\n", e == null() ? "null" : e->toString().__CStr());
#endif
          G2X_LOG("main: exception, stopping");
          G2X_WIIU_EARLY_STOP();
          return -1;
      }
      G2X_LOG("main: exit");
      G2X_WIIU_EARLY_STOP();
      return 0;
   }
   #if 0
   }
   }
   #endif

#endif


