#include <hxcpp.h>
#include <hxMath.h>

#ifdef HX_WINRT
#include<Roapi.h>
#endif

#if defined(__WIIU__) && defined(HXCPP_WIIU_CONSOLE)
#include <whb/log.h>
#include <whb/log_console.h>
#define BOOT_LOG(msg) do { WHBLogPrint(msg); WHBLogConsoleDraw(); } while(0)
#elif defined(__WIIU__) && defined(HXCPP_WIIU_UDP_LOG)
#include <whb/log.h>
#define BOOT_LOG(msg) WHBLogPrint(msg)
#else
#define BOOT_LOG(msg)
#endif

namespace hx
{

void Boot()
{
   BOOT_LOG("Boot: enter");
   //__hxcpp_enable(false);
   #ifdef HX_WINRT
   HRESULT hr = ::RoInitialize(  RO_INIT_MULTITHREADED );
   #endif

	#ifdef GPH
	 setvbuf( stdout , 0 , _IONBF , 0 );
	 setvbuf( stderr , 0 , _IONBF , 0 );
	#endif

   BOOT_LOG("Boot: stdlibs");
   __hxcpp_stdlibs_boot();
   BOOT_LOG("Boot: Object");
   Object::__boot();
   BOOT_LOG("Boot: Dynamic");
	Dynamic::__boot();
	BOOT_LOG("Boot: Class");
	hx::Class_obj::__boot();
	BOOT_LOG("Boot: String");
	String::__boot();
	BOOT_LOG("Boot: Anon");
	Anon_obj::__boot();
	BOOT_LOG("Boot: ArrayBase");
	ArrayBase::__boot();
	BOOT_LOG("Boot: EnumBase");
	EnumBase_obj::__boot();
	BOOT_LOG("Boot: Math");
   Math_obj::__boot();
   BOOT_LOG("Boot: done");
}

}


