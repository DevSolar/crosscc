#ifndef CROSSCC_SRC_CMDLINE_H
#define CROSSCC_SRC_CMDLINE_H

#include "support/cc_include.h"

typedef struct
{
    vec( string ) args;
    vec( string ) env;
    vec( string ) bg_args;
    vec( string ) bg_env;
} cmdline_t;

#include <stdbool.h>

void cmdline_init( cmdline_t * cmd );
void cmdline_cleanup( cmdline_t * cmd );
bool build_cmdline( cmdline_t * cmd );

#endif
