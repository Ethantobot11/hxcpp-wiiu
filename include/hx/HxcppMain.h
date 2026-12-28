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

   #if defined(__WII__)
   // Wii (libogc): FAT init gives access to sd:/ for file/save paths.
   #include <fat.h>
   #include <sdcard/wiisd_io.h>
   #include <ogc/lwp.h>
   #include <unistd.h>
   // SDL2's Wii video backend pumps the USB keyboard via KEYBOARD_GetEvent();
   // the libwiikeyboard queue must be initialized first or real hardware
   // takes a DSI exception (DAR=0) in __lwp_queue_firstnodeI.
   #include <wiikeyboard/keyboard.h>
   // 1 if the SD card was mounted, 0 otherwise (queried by G2X-Wii).
   int hx_wii_sd_mounted = 0;
   // Mount the SD card on a worker thread with a timeout: on some vWii
   // consoles (evWii/cafe2wii patches) the SD mount can block in IOS forever
   // and freeze a channel launch. fatInitDefault() is not used because it
   // also probes USB storage (slow/blocking) and the game only needs sd:.
   static volatile int hx_wii_sd_state = 0; // 0 pending, 1 mounted, 2 failed
   static unsigned char hx_wii_sd_stack[16 * 1024] __attribute__((aligned(32)));
   static void *hx_wii_sd_thread(void *arg)
   {
      (void)arg;
      bool ok = __io_wiisd.startup() && fatMountSimple("sd", &__io_wiisd);
      hx_wii_sd_state = ok ? 1 : 2;
      return 0;
   }
   #endif

   #if defined(__WIIU__)
   // ---- Hard-crash logger -------------------------------------------
   // A PowerPC exception (bad memory access, illegal instruction, ...)
   // normally just freezes the console. This handler dumps the context to
   // the UDP log and to DELTASHIT/Crash/cpp_crash.log before hanging.
   #include <coreinit/exception.h>
   #include <coreinit/context.h>
   #include <stdio.h>
   #include <time.h>
   #include <sys/stat.h>

   // Opened once at startup: a crash handler must not touch the filesystem
   // itself, or it deadlocks and the interesting registers are never logged.
   static FILE *g2x_crash_file = 0;

   // Psych-style timestamp, pre-warmed at startup so the crash path does not
   // have to allocate for the time zone data.
   static void g2x_crash_stamp(char *out, int inSize)
   {
      time_t now = time(0);
      struct tm *tm = localtime(&now);
      if (tm)
         strftime(out, inSize, "[%Y-%m-%d %H:%M:%S]", tm);
      else
         out[0] = 0;
   }

   static void g2x_crash_open()
   {
      mkdir("fs:/vol/external01/DELTASHIT", 0777);
      mkdir("fs:/vol/external01/DELTASHIT/Logs", 0777);

      // Archive the previous session's crash log, so every run has its own.
      struct stat st;
      const char *crashPath = "fs:/vol/external01/DELTASHIT/Logs/cpp_crash.log";
      if (stat(crashPath, &st) == 0 && st.st_size > 0)
      {
         char archive[128], stamp[32], clean[32];
         g2x_crash_stamp(stamp, sizeof(stamp));
         // [2026-12-20 21:42:14] -> 2026-12-20_21-42-14
         int j = 0;
         for (int i = 0; stamp[i] && j < 30; i++)
         {
            char c = stamp[i];
            if ((c >= '0' && c <= '9') || c == '-') clean[j++] = c;
            else if (c == ':') clean[j++] = '-';
            else if (c == ' ') clean[j++] = '_';
         }
         clean[j] = 0;
         sprintf(archive, "fs:/vol/external01/DELTASHIT/Logs/cpp_crash_%s.log", clean);
         rename(crashPath, archive);
      }

      g2x_crash_file = fopen(crashPath, "a");
      char stamp[32];
      g2x_crash_stamp(stamp, sizeof(stamp));
      if (g2x_crash_file)
      {
         fprintf(g2x_crash_file, "%s [INFO] native crash logger ready\n", stamp);
         fflush(g2x_crash_file);
      }
   }

   static void g2x_crash_log(const char *inMessage)
   {
      char stamp[32];
      g2x_crash_stamp(stamp, sizeof(stamp));
      char line[192];
      sprintf(line, "%s %s", stamp, inMessage);
      // UDP / console only - no filesystem access here.
      #if defined(HXCPP_WIIU_UDP_LOG) || defined(HXCPP_WIIU_CONSOLE)
      WHBLogPrint(line);
      #ifdef HXCPP_WIIU_CONSOLE
      WHBLogConsoleDraw();
      #endif
      #endif
      if (g2x_crash_file)
      {
         fprintf(g2x_crash_file, "%s\n", line);
         fflush(g2x_crash_file);
      }
   }

   static BOOL g2x_exception_handler(OSContext *ctx)
   {
      char buf[128];
      g2x_crash_log("========== [CRASH] PPC EXCEPTION ==========");
      sprintf(buf, "[CRASH] srr0=%08x srr1=%08x lr=%08x", ctx->srr0, ctx->srr1, ctx->lr);
      g2x_crash_log(buf);
      sprintf(buf, "[CRASH] dar=%08x dsisr=%08x ctr=%08x xer=%08x cr=%08x",
         ctx->dar, ctx->dsisr, ctx->ctr, ctx->xer, ctx->cr);
      g2x_crash_log(buf);
      for (int i = 0; i < 32; i += 2)
      {
         sprintf(buf, "[CRASH] r%02d=%08x r%02d=%08x", i, ctx->gpr[i], i + 1, ctx->gpr[i + 1]);
         g2x_crash_log(buf);
      }
      // Return addresses on the crashing stack, to find the caller chain.
      unsigned *sp = (unsigned *)(size_t)ctx->gpr[1];
      if (sp)
      {
         int found = 0;
         for (int i = 0; i < 256 && found < 12; i++)
         {
            unsigned v = sp[i];
            if (v >= 0x02000000 && v < 0x10000000)
            {
               sprintf(buf, "[STACK] +%03x=%08x", i * 4, v);
               g2x_crash_log(buf);
               found++;
            }
         }
      }
      g2x_crash_log("========== [CRASH] END ==========");
      // Close the file so the FAT entry is synced to the SD card before we
      // freeze - an open handle would lose everything on a power-off.
      if (g2x_crash_file)
      {
         fclose(g2x_crash_file);
         g2x_crash_file = 0;
      }
      while (true) { }
      return FALSE;
   }

   static void g2x_install_exception_handlers()
   {
      g2x_crash_open();
      OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_DSI, g2x_exception_handler);
      OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_ISI, g2x_exception_handler);
      OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_PROGRAM, g2x_exception_handler);
      OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_ALIGNMENT, g2x_exception_handler);
      OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_MACHINE_CHECK, g2x_exception_handler);
   }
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
   extern "C" void __real___init();
   extern "C" void __wrap___init()
   {
      G2X_WIIU_EARLY_INIT();
      G2X_LOG("crt: static init enter");
      // Run the table in wut's original (backwards) order: libgcc/libstdc++
      // and the hxcpp runtime are linked last, so they initialize first and
      // the game/haxelib code after them - the order hxcpp expects.
      __real___init();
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
   #if defined(__WII__) && defined(main) && !defined(SDL_MAIN_HANDLED)
   // SDL2 Wii's SDL_main.h redefines main -> SDL_main; undo it so hxcpp's
   // real entry point below keeps its name.
   #undef main
   #endif
   int main(int argc,char **argv)
   {
      _hxcpp_argc = argc;
      _hxcpp_argv = argv;
   #endif
      HX_TOP_OF_STACK
      G2X_WIIU_EARLY_INIT();
      #if defined(__WIIU__)
      g2x_install_exception_handlers();
      #elif defined(__WII__)
      // Wii: mount the SD card (sd:/) on a worker thread with a 10 s timeout.
      // If the mount hangs (some vWii channel setups) the app carries on
      // without SD instead of freezing. See hx_wii_sd_thread above.
      {
         lwp_t sdThread;
         if (LWP_CreateThread(&sdThread, hx_wii_sd_thread, 0, hx_wii_sd_stack,
               sizeof(hx_wii_sd_stack), 48) == 0)
         {
            for (int i = 0; i < 1000 && hx_wii_sd_state == 0; i++)
               usleep(10000);
         }
         hx_wii_sd_mounted = (hx_wii_sd_state == 1) ? 1 : 0;
      }
      // Initialize the USB keyboard queue (used by SDL2's Wii backend).
      KEYBOARD_Init(0);
      #endif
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


