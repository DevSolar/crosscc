#include "support/greatest.h"

#define SOLOG_IMPLEMENTATION ( SOLOG_FEATURE_LEVEL | SOLOG_FEATURE_COLOR | SOLOG_FEATURE_FILE | SOLOG_FEATURE_LINE )
#define SOLOG_SZ_FILE 12
#define SOLOG_SZ_LINE 6
#include "support/solog.h"

SUITE_EXTERN( utils_suite );
SUITE_EXTERN( context_suite );
SUITE_EXTERN( options_suite );
SUITE_EXTERN( expand_suite );
SUITE_EXTERN( config_suite );
SUITE_EXTERN( sysroot_suite );
SUITE_EXTERN( cmdline_suite );
SUITE_EXTERN( execute_suite );

GREATEST_MAIN_DEFS();

int main( int argc, char * argv[] )
{
    GREATEST_MAIN_BEGIN();
    solog_config.level = SOLOG_LVL_FAIL;
    RUN_SUITE( utils_suite );
    RUN_SUITE( context_suite );
    RUN_SUITE( options_suite );
    RUN_SUITE( expand_suite );
    RUN_SUITE( config_suite );
    RUN_SUITE( sysroot_suite );
    RUN_SUITE( cmdline_suite );
    RUN_SUITE( execute_suite );
    GREATEST_MAIN_END();
}
