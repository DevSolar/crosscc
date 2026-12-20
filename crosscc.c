#ifndef NDEBUG
#define SOLOG_IMPLEMENTATION ( SOLOG_FEATURE_LEVEL | SOLOG_FEATURE_COLOR | SOLOG_FEATURE_FILE | SOLOG_FEATURE_LINE )
#define SOLOG_SZ_FILE 16
#define SOLOG_SZ_LINE 6
#else
#define SOLOG_IMPLEMENTATION
#endif
#include "support/solog.h"

#include "context.h"
#include "options.h"
#include "config.h"
#include "sysroot.h"
#include "cmdline.h"
#include "execute.h"
#include "targets.h"
#include "utils.h"

#include <stdlib.h>

static bool init_log_level( void )
{
    char const * env_log = getenv( "CROSSCC_LOG" );

    if ( env_log != NULL )
    {
        if ( stricmp( env_log, "debug" ) == 0 )
        {
            solog_config.level = SOLOG_LVL_DEBUG;
            return true;
        }

        if ( stricmp( env_log, "trace" ) == 0 )
        {
            solog_config.level = SOLOG_LVL_TRACE;
            return true;
        }
    }

    solog_config.level = SOLOG_LVL_WARN;
    return false;
}

int main( int argc, char * argv[] )
{
    int rc = EXIT_SUCCESS;
    bool env_log = init_log_level();

    ctx_init();

    if ( ! parse_options( argc, argv ) )
    {
        rc = EXIT_FAILURE;
        goto cleanup;
    }

    if ( ! env_log )
    {
        switch ( g_ctx.verbose )
        {
            case 0:
                solog_config.level = SOLOG_LVL_ERR;
                break;
            case 1:
                solog_config.level = g_ctx.dryrun ? SOLOG_LVL_INFO : SOLOG_LVL_WARN;
                break;
            default:
                solog_config.level = SOLOG_LVL_INFO;
                break;
        }
    }

    if ( g_ctx.help )
    {
        help();
    }
    else if ( g_ctx.version )
    {
        version();
    }
    else if ( g_ctx.info )
    {
        if ( ! load_ini() )
        {
            rc = EXIT_FAILURE;
            goto cleanup;
        }

        list_targets();
    }
    else if ( g_ctx.xtract )
    {
        if ( ! load_ini() || ! list_links() )
        {
            rc = EXIT_FAILURE;
            goto cleanup;
        }
    }
    else
    {
        cmdline_t cmd;
        cmdline_init( &cmd );

        if ( ! load_ini() ||
             ! resolve_mode() ||
             ! load_target_ini() ||
             ! provision_sysroot() ||
             ! build_cmdline( &cmd ) )
        {
            rc = EXIT_FAILURE;
            cmdline_cleanup( &cmd );
            goto cleanup;
        }

        rc = execute_cmdline( &cmd );
        cmdline_cleanup( &cmd );
    }

cleanup:
    ctx_cleanup();
    return rc;
}
