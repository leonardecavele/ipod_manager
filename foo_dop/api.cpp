#include "stdafx.h"

// Fourth component of version no longer used
dop::ipod_manager_control_t::version_data_t g_version = {0, 7, 3, 0};

/** Declare some information about our component */
DECLARE_COMPONENT_VERSION_COPY("foo_pod",
pfc::string8()
	<< g_version.m_major << "."
	<< g_version.m_minor1 << "."
	<< g_version.m_minor2 << "-touch.4"
	,
"compiled: " __DATE__ "\n"
"Independent fork of iPod manager for the iPod touch 4G (experimental)\n"
"Original component written by musicmusic\n"
"Copyright (C) 2006-2017\n\n"
"zlib: Copyright (C) 1995-2010 Jean-loup Gailly and Mark Adler"
);

class ipod_manager_control : public dop::ipod_manager_control_t
{
	virtual api_version_t get_api_version() {return dop::ipod_manager_control_t::api_version_current;}
	virtual void get_component_version (dop::ipod_manager_control_t::version_data_t & p_out) { p_out = g_version; }
};

service_factory_single_t<ipod_manager_control> g_ipod_manager_control;