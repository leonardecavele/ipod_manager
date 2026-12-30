#ifdef _WIN32
#include "../foo_dop/itunes_automation.h"
#include <iostream>

#ifdef _MSC_VER
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uuid.lib")
#endif

namespace
{
	// Exercise the real late-bound calls without launching iTunes or touching a device.
	struct dispatch final : IDispatch
	{
		ULONG references = 1;
		dispatch* browser = nullptr;
		unsigned puts = 0;

		ULONG STDMETHODCALLTYPE AddRef() override { return ++references; }
		ULONG STDMETHODCALLTYPE Release() override { return --references; }
		HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { return E_NOINTERFACE; }
		HRESULT STDMETHODCALLTYPE GetTypeInfoCount(UINT*) override { return E_NOTIMPL; }
		HRESULT STDMETHODCALLTYPE GetTypeInfo(UINT, LCID, ITypeInfo**) override { return E_NOTIMPL; }

		HRESULT STDMETHODCALLTYPE GetIDsOfNames(REFIID, LPOLESTR* names, UINT count, LCID, DISPID* id) override
		{
			if (count != 1)
				return DISP_E_UNKNOWNNAME;
			const std::wstring_view name(names[0]);
			if (browser && name == L"BrowserWindow")
				*id = 1;
			else if (!browser && name == L"Minimized")
				*id = 2;
			else if (browser && name == L"CreatePlaylistInSource")
				*id = 3;
			else
				return DISP_E_UNKNOWNNAME;
			return S_OK;
		}

		static HRESULT STDMETHODCALLTYPE describe(EXCEPINFO* info)
		{
			info->bstrDescription = SysAllocString(L"Lecture seule (acc\u00e8s refus\u00e9)");
			return S_OK;
		}

		HRESULT STDMETHODCALLTYPE Invoke(DISPID id, REFIID, LCID, WORD flags, DISPPARAMS* args,
			VARIANT* result, EXCEPINFO* info, UINT*) override
		{
			if (id == 1 && browser && flags == DISPATCH_PROPERTYGET && result && !args->cArgs)
			{
				result->vt = VT_DISPATCH;
				result->pdispVal = browser;
				browser->AddRef();
				return S_OK;
			}
			if (id == 2 && !browser && flags == DISPATCH_PROPERTYPUT
				&& args->cNamedArgs == 1 && args->rgdispidNamedArgs && *args->rgdispidNamedArgs == DISPID_PROPERTYPUT
				&& args->cArgs == 1 && args->rgvarg && args->rgvarg->vt == VT_BOOL && args->rgvarg->boolVal == VARIANT_TRUE)
			{
				++puts;
				return S_OK;
			}
			if (id == 3 && flags == DISPATCH_METHOD && info)
			{
				info->scode = static_cast<SCODE>(0xA0040203u); // ITUNES_E_OBJECTLOCKED
				info->pfnDeferredFillIn = describe;
				return DISP_E_EXCEPTION;
			}
			return DISP_E_MEMBERNOTFOUND;
		}
	};
}

int main()
{
	dispatch application, window;
	application.browser = &window;
	try
	{
		auto app = ipod::itunes::value::take_dispatch(&application);
		app.minimize_browser();
		app.create(L"Test", &app);
		return 1;
	}
	catch (const std::runtime_error& error)
	{
		const std::string_view message(error.what());
		if (message.find("CreatePlaylistInSource") == message.npos || message.find("0xA0040203") == message.npos
			|| message.find("manual music management") == message.npos
			|| message.find(u8"acc\u00e8s refus\u00e9") == message.npos)
		{
			std::cerr << "Unexpected iTunes diagnostic: " << message << '\n';
			return 1;
		}
	}
	return window.puts == 1 && window.references == 1 && application.references == 0 ? 0 : 1;
}
#else
int main() {}
#endif
