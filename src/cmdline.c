#include "cmdline.h"

#include "context.h"
#include "utils.h"
#include "support/solog.h"

#include <stdlib.h>
#include <string.h>

void cmdline_init( cmdline_t * cmd )
{
    if ( ! cmd )
    {
        return;
    }

    init( &cmd->args );
    init( &cmd->env );
    init( &cmd->bg_args );
    init( &cmd->bg_env );
}

void cmdline_cleanup( cmdline_t * cmd )
{
    if ( ! cmd )
    {
        return;
    }

    cleanup( &cmd->args );
    cleanup( &cmd->env );
    cleanup( &cmd->bg_args );
    cleanup( &cmd->bg_env );
}

static bool is_truthy( char const * val )
{
    if ( ! val || ! *val )
    {
        return false;
    }

    return ( stricmp( val, "true" ) == 0 ||
             stricmp( val, "1" ) == 0 ||
             stricmp( val, "yes" ) == 0 ||
             stricmp( val, "on" ) == 0 );
}

static bool collect_token_cb( string * token, void * udata )
{
    vec( string ) * list = (vec( string ) *)udata;

    if ( token && size( token ) > 0 )
    {
        string copy;
        init( &copy );
        push_fmt( &copy, first( token ) );
        push( list, copy );
    }

    return true;
}

static bool collect_trimmed_token_cb( string * token, void * udata )
{
    vec( string ) * list = (vec( string ) *)udata;

    if ( token && size( token ) > 0 )
    {
        string copy;
        init( &copy );
        push_fmt( &copy, first( token ) );
        ltrim_str( &copy );
        rtrim_str( &copy );

        if ( size( &copy ) > 0 )
        {
            push( list, copy );
        }
        else
        {
            cleanup( &copy );
        }
    }

    return true;
}

static string resolve_binary( char const * section )
{
    string binaries = get_setting_expanded( section, "binary" );
    string resolved;
    vec( string ) tokens;
    vec( candidate_t ) candidates;

    init( &resolved );
    init( &tokens );
    init( &candidates );

    if ( size( &binaries ) == 0 )
    {
        cleanup( &binaries );
        return resolved;
    }

    if ( foreach( first( &binaries ), ";", collect_trimmed_token_cb, &tokens ) < 0 )
    {
        SOLOG( ERR, "Failed to parse [%s].binary: '%s'", section, first( &binaries ) );
        cleanup( &candidates );
        cleanup( &tokens );
        cleanup( &binaries );
        return resolved;
    }

    for ( size_t i = 0; i < size( &tokens ); ++i )
    {
        string * tok = get( &tokens, i );
        candidate_t cand;

        if ( strchr( first( tok ), '/' ) != NULL || strchr( first( tok ), '\\' ) != NULL )
        {
            cand.env = NULL;
            cand.path = first( tok );
        }
        else
        {
            cand.env = "PATH";
            cand.path = first( tok );
        }

        push( &candidates, cand );
    }

    if ( size( &candidates ) > 0 )
    {
        resolved = find_first( candidates );

        if ( size( &resolved ) == 0 )
        {
            string * fallback = get( &tokens, 0 );
            push_fmt( &resolved, first( fallback ) );
            SOLOG( DEBUG, "Binary for [%s] not found in PATH, falling back to '%s'", section, first( &resolved ) );
        }
        else
        {
            SOLOG( DEBUG, "Resolved [%s].binary to '%s'", section, first( &resolved ) );
        }
    }

    cleanup( &candidates );
    cleanup( &tokens );
    cleanup( &binaries );
    return resolved;
}

static void append_flags( cmdline_t * cmd, vec( string ) * list, char const * section, char const * key )
{
    string val;

    if ( ! section || ! *section || ! key || ! *key )
    {
        return;
    }

    val = get_setting_expanded( section, key );

    if ( size( &val ) > 0 )
    {
        if ( foreach( first( &val ), " \t", collect_token_cb, list ) < 0 )
        {
            SOLOG( ERR, "Failed to parse [%s].%s: '%s'", section, key, first( &val ) );
            cleanup( &val );
            cmdline_cleanup( cmd );
            exit( EXIT_FAILURE );
        }
    }

    cleanup( &val );
}

static void append_mode_flags( cmdline_t * cmd, vec( string ) * list, char const * supermode, char const * mode, char const * key )
{
    if ( supermode && *supermode )
    {
        append_flags( cmd, list, supermode, key );
    }

    append_flags( cmd, list, mode, key );
}

static bool needs_runner( char const * supermode, char const * mode )
{
    string val;
    bool result = false;

    if ( strcmp( mode, "runner" ) == 0 )
    {
        return false;
    }

    val = get_setting_expanded( mode, "runner" );

    if ( size( &val ) == 0 && supermode && *supermode )
    {
        cleanup( &val );
        val = get_setting_expanded( supermode, "runner" );
    }

    result = is_truthy( first( &val ) );
    cleanup( &val );
    return result;
}

void build_cmdline( cmdline_t * cmd )
{
    char const * mode;
    string * sm;
    char const * supermode;
    bool use_runner;
    string tool_bin;

    if ( ! cmd )
    {
        return;
    }

    if ( size( &g_ctx.mode ) == 0 )
    {
        SOLOG( ERR, "No mode specified for build_cmdline()." );
        cmdline_cleanup( cmd );
        exit( EXIT_FAILURE );
    }

    mode = first( &g_ctx.mode );
    sm = get_setting( "supermodes", mode );
    supermode = ( sm && size( sm ) > 0 ) ? first( sm ) : NULL;
    use_runner = needs_runner( supermode, mode );

    /* 1. Runner executable & runner flags */
    if ( use_runner )
    {
        string runner_bin = resolve_binary( "runner" );

        if ( size( &runner_bin ) == 0 )
        {
            SOLOG( ERR, "[runner].binary is not configured" );
            cleanup( &runner_bin );
            cmdline_cleanup( cmd );
            exit( EXIT_FAILURE );
        }

        push( &cmd->args, runner_bin );
        append_flags( cmd, &cmd->args, "runner", "flags" );
    }

    /* 2. Resolved tool binary */
    tool_bin = resolve_binary( mode );

    if ( size( &tool_bin ) == 0 )
    {
        SOLOG( ERR, "[%s].binary is not configured", mode );
        cleanup( &tool_bin );
        cmdline_cleanup( cmd );
        exit( EXIT_FAILURE );
    }

    push( &cmd->args, tool_bin );

    /* 3. Supermode flags & 4. Mode flags */
    append_mode_flags( cmd, &cmd->args, supermode, mode, "flags" );

    /* 5. Build mode flags (debug / release) */
    if ( size( &g_ctx.build ) > 0 )
    {
        char const * build = first( &g_ctx.build );

        if ( stricmp( build, "debug" ) == 0 )
        {
            /* [runner].debug is reserved for mode=debugger, not mode=runner */
            if ( ! str_eq( &g_ctx.mode, "runner" ) )
            {
                append_mode_flags( cmd, &cmd->args, supermode, mode, "debug" );
            }
        }
        else if ( stricmp( build, "release" ) == 0 )
        {
            append_mode_flags( cmd, &cmd->args, supermode, mode, "release" );
        }
        else
        {
            SOLOG( ERR, "Invalid build option '%s' (expected 'debug' or 'release')", build );
            cmdline_cleanup( cmd );
            exit( EXIT_FAILURE );
        }
    }

    /* 6. Optimization override flags (speed / size / default) */
    if ( size( &g_ctx.optimize ) > 0 )
    {
        char const * opt = first( &g_ctx.optimize );

        if ( stricmp( opt, "speed" ) == 0 )
        {
            append_mode_flags( cmd, &cmd->args, supermode, mode, "speed" );
        }
        else if ( stricmp( opt, "size" ) == 0 )
        {
            append_mode_flags( cmd, &cmd->args, supermode, mode, "size" );
        }
        else if ( stricmp( opt, "default" ) != 0 )
        {
            SOLOG( ERR, "Invalid optimize option '%s' (expected 'speed', 'size', or 'default')", opt );
            cmdline_cleanup( cmd );
            exit( EXIT_FAILURE );
        }
    }

    /* 7. Sanitizer flags */
    if ( g_ctx.sanitize )
    {
        append_mode_flags( cmd, &cmd->args, supermode, mode, "sanitize" );
    }

    /* 8. Profiling flags */
    if ( g_ctx.profile )
    {
        append_mode_flags( cmd, &cmd->args, supermode, mode, "profile" );
    }

    /* 9. Linkage flags (static / shared) */
    {
        string sys_link;
        char const * link = NULL;

        init( &sys_link );

        if ( size( &g_ctx.link ) > 0 )
        {
            link = first( &g_ctx.link );
        }
        else
        {
            sys_link = get_setting_expanded( "sysroot", "link" );

            if ( size( &sys_link ) > 0 )
            {
                link = first( &sys_link );
            }
        }

        if ( link != NULL )
        {
            if ( stricmp( link, "static" ) == 0 )
            {
                append_mode_flags( cmd, &cmd->args, supermode, mode, "static" );
            }
            else if ( stricmp( link, "shared" ) == 0 )
            {
                append_mode_flags( cmd, &cmd->args, supermode, mode, "shared" );
            }
            else
            {
                SOLOG( ERR, "Invalid link option '%s' (expected 'static' or 'shared')", link );
                cleanup( &sys_link );
                cmdline_cleanup( cmd );
                exit( EXIT_FAILURE );
            }
        }

        cleanup( &sys_link );
    }

    /* 10. User passthrough arguments */
    for ( size_t i = 0; i < size( &g_ctx.passthrough ); ++i )
    {
        string * arg = get( &g_ctx.passthrough, i );
        string copy;
        init( &copy );
        push_fmt( &copy, first( arg ) );
        push( &cmd->args, copy );
    }

    /* 11. Post flags */
    append_mode_flags( cmd, &cmd->args, supermode, mode, "post_flags" );

    /* 12. Environment variables */
    append_flags( cmd, &cmd->env, "sysroot", "env" );

    if ( use_runner )
    {
        append_flags( cmd, &cmd->env, "runner", "env" );
    }

    append_mode_flags( cmd, &cmd->env, supermode, mode, "env" );

    /* 13. Background runner for mode=debugger when [runner].debug is configured */
    if ( str_eq( &g_ctx.mode, "debugger" ) )
    {
        string runner_debug = get_setting_expanded( "runner", "debug" );

        if ( size( &runner_debug ) > 0 )
        {
            string runner_bin = resolve_binary( "runner" );

            if ( size( &runner_bin ) == 0 )
            {
                SOLOG( ERR, "[runner].binary is not configured" );
                cleanup( &runner_bin );
                cleanup( &runner_debug );
                cmdline_cleanup( cmd );
                exit( EXIT_FAILURE );
            }

            push( &cmd->bg_args, runner_bin );
            append_flags( cmd, &cmd->bg_args, "runner", "flags" );

            if ( foreach( first( &runner_debug ), " \t", collect_token_cb, &cmd->bg_args ) < 0 )
            {
                SOLOG( ERR, "Failed to parse [runner].debug: '%s'", first( &runner_debug ) );
                cleanup( &runner_debug );
                cmdline_cleanup( cmd );
                exit( EXIT_FAILURE );
            }

            for ( size_t i = 0; i < size( &g_ctx.passthrough ); ++i )
            {
                string * arg = get( &g_ctx.passthrough, i );
                string copy;
                init( &copy );
                push_fmt( &copy, first( arg ) );
                push( &cmd->bg_args, copy );
            }

            append_flags( cmd, &cmd->bg_args, "runner", "post_flags" );
            append_flags( cmd, &cmd->bg_env, "sysroot", "env" );
            append_flags( cmd, &cmd->bg_env, "runner", "env" );
        }

        cleanup( &runner_debug );
    }
}
