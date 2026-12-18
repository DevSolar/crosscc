#ifndef CROSSCC_SRC_CONFIG_H
#define CROSSCC_SRC_CONFIG_H

#include "support/cc_include.h"

#include <stdbool.h>

bool parse_ini_file( char const * filename, map( string, string ) * settings );
bool load_ini( void );
bool resolve_mode( void );
bool load_target_ini( void );

#endif
