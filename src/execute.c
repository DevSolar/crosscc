#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "execute.h"

#include "context.h"
#include "support/solog.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <process.h>
#include <windows.h>
#else
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

static void print_dryrun_one( vec( string ) * env, vec( string ) * args, bool background )
{
    string line;
    size_t i;

    init( &line );

    for ( i = 0; i < size( env ); ++i )
    {
        string * e = get( env, i );
        char const * s = first( e );

        if ( strchr( s, ' ' ) != NULL || strchr( s, '\t' ) != NULL )
        {
            char const * eq = strchr( s, '=' );

            if ( eq != NULL )
            {
                push( &line, ' ' );
                push_n( &line, s, (size_t)( eq - s ) + 1 );
                push_fmt( &line, "\"", eq + 1, "\"" );
            }
            else
            {
                push_fmt( &line, " \"", s, "\"" );
            }
        }
        else
        {
            push_fmt( &line, " ", s );
        }
    }

    for ( i = 0; i < size( args ); ++i )
    {
        string * a = get( args, i );
        char const * s = first( a );

        if ( strchr( s, ' ' ) != NULL || strchr( s, '\t' ) != NULL )
        {
            push_fmt( &line, " \"", s, "\"" );
        }
        else
        {
            push_fmt( &line, " ", s );
        }
    }

    if ( background )
    {
        push_fmt( &line, " &" );
    }

    SOLOG( INFO, "[dryrun]%s", first( &line ) );
    cleanup( &line );
}

static void print_dryrun( cmdline_t * cmd )
{
    if ( size( &cmd->bg_args ) > 0 )
    {
        print_dryrun_one( &cmd->bg_env, &cmd->bg_args, true );
    }

    print_dryrun_one( &cmd->env, &cmd->args, false );
}

#ifndef _WIN32
static void apply_env_posix( vec( string ) * env )
{
    for ( size_t i = 0; i < size( env ); ++i )
    {
        string * entry = get( env, i );
        char const * s = first( entry );
        char const * eq = strchr( s, '=' );

        if ( eq && eq > s )
        {
            string key;
            init( &key );
            push_n( &key, s, (size_t)( eq - s ) );
            setenv( first( &key ), eq + 1, 1 );
            cleanup( &key );
        }
        else
        {
            SOLOG( WARN, "Ignoring malformed env entry '%s'", s );
        }
    }
}
#else
static void apply_env_win32( vec( string ) * env )
{
    for ( size_t i = 0; i < size( env ); ++i )
    {
        string * entry = get( env, i );
        _putenv( first( entry ) );
    }
}

static void quote_arg_win32( string * out, char const * arg )
{
    char const * p;

    if ( *arg != '\0' && strpbrk( arg, " \t\"" ) == NULL )
    {
        push_fmt( out, arg );
        return;
    }

    push( out, '"' );

    for ( p = arg; *p != '\0'; ++p )
    {
        size_t backslashes = 0;

        while ( *p == '\\' )
        {
            ++backslashes;
            ++p;
        }

        if ( *p == '\0' )
        {
            for ( size_t n = 0; n < backslashes * 2; ++n )
            {
                push( out, '\\' );
            }

            break;
        }
        else if ( *p == '"' )
        {
            for ( size_t n = 0; n < backslashes * 2 + 1; ++n )
            {
                push( out, '\\' );
            }

            push( out, '"' );
        }
        else
        {
            for ( size_t n = 0; n < backslashes; ++n )
            {
                push( out, '\\' );
            }

            push( out, *p );
        }
    }

    push( out, '"' );
}
#endif

static char ** build_argv( vec( string ) * args )
{
    size_t argc = size( args );
    char ** argv = malloc( ( argc + 1 ) * sizeof( char * ) );

    if ( ! argv )
    {
        SOLOG( ERR, "Out of memory allocating argv." );
        return NULL;
    }

    for ( size_t i = 0; i < argc; ++i )
    {
        string * arg = get( args, i );
        argv[i] = first( arg );
    }

    argv[argc] = NULL;
    return argv;
}

static void log_cmd_debug( char const * label, vec( string ) * env, char ** argv, size_t argc )
{
    if ( solog_config.level <= SOLOG_LVL_DEBUG )
    {
        for ( size_t i = 0; i < size( env ); ++i )
        {
            string * e = get( env, i );
            SOLOG( DEBUG, "%s env[%zu] = '%s'", label, i, first( e ) );
        }

        for ( size_t i = 0; i < argc; ++i )
        {
            SOLOG( DEBUG, "%s argv[%zu] = '%s'", label, i, argv[i] );
        }
    }
}

#ifdef _WIN32
static void build_quoted_win32( vec( string ) * quoted, char ** argv, size_t argc )
{
    init( quoted );

    for ( size_t i = 0; i < argc; ++i )
    {
        string q;
        init( &q );
        quote_arg_win32( &q, argv[i] );
        push( quoted, q );
    }

    for ( size_t i = 0; i < argc; ++i )
    {
        string * q = get( quoted, i );
        argv[i] = first( q );
    }
}
#endif

int execute_cmdline( cmdline_t * cmd )
{
    char ** argv;
    char ** bg_argv = NULL;
    bool has_bg;

    if ( ! cmd || size( &cmd->args ) == 0 )
    {
        SOLOG( ERR, "Empty command line, nothing to execute." );
        return EXIT_FAILURE;
    }

    if ( g_ctx.dryrun )
    {
        print_dryrun( cmd );
        return EXIT_SUCCESS;
    }

    has_bg = size( &cmd->bg_args ) > 0;
    argv = build_argv( &cmd->args );

    if ( ! argv )
    {
        return EXIT_FAILURE;
    }

    if ( has_bg )
    {
        bg_argv = build_argv( &cmd->bg_args );

        if ( ! bg_argv )
        {
            free( argv );
            return EXIT_FAILURE;
        }

        log_cmd_debug( "bg", &cmd->bg_env, bg_argv, size( &cmd->bg_args ) );
    }

    log_cmd_debug( "fg", &cmd->env, argv, size( &cmd->args ) );

#ifdef _WIN32
    {
        intptr_t bg_handle = -1;
        char const * prog = argv[0];
        vec( string ) quoted;
        intptr_t rc;

        if ( has_bg )
        {
            char const * bg_prog = bg_argv[0];
            vec( string ) bg_quoted;

            apply_env_win32( &cmd->bg_env );
            build_quoted_win32( &bg_quoted, bg_argv, size( &cmd->bg_args ) );
            bg_handle = _spawnvp( _P_NOWAIT, bg_prog, (char const * const *)bg_argv );
            cleanup( &bg_quoted );
            free( bg_argv );

            if ( bg_handle == -1 )
            {
                SOLOG( ERR, "Failed to start background '%s': %s", bg_prog, strerror( errno ) );
                free( argv );
                return EXIT_FAILURE;
            }
        }

        apply_env_win32( &cmd->env );
        build_quoted_win32( &quoted, argv, size( &cmd->args ) );
        rc = _spawnvp( _P_WAIT, prog, (char const * const *)argv );

        if ( bg_handle != -1 )
        {
            HANDLE h = (HANDLE)bg_handle;

            if ( WaitForSingleObject( h, 0 ) == WAIT_TIMEOUT )
            {
                TerminateProcess( h, 1 );
                WaitForSingleObject( h, 1000 );
            }

            CloseHandle( h );
        }

        if ( rc == -1 )
        {
            SOLOG( ERR, "Failed to execute '%s': %s", prog, strerror( errno ) );
            cleanup( &quoted );
            free( argv );
            return EXIT_FAILURE;
        }

        cleanup( &quoted );
        free( argv );
        return (int)rc;
    }
#else
    {
        pid_t bg_pid = -1;
        pid_t pid;

        if ( has_bg )
        {
            fflush( stdout );
            fflush( stderr );
            bg_pid = fork();

            if ( bg_pid < 0 )
            {
                SOLOG( ERR, "fork() failed for background runner: %s", strerror( errno ) );
                free( bg_argv );
                free( argv );
                return EXIT_FAILURE;
            }

            if ( bg_pid == 0 )
            {
                apply_env_posix( &cmd->bg_env );
                execvp( bg_argv[0], bg_argv );
                SOLOG( ERR, "Failed to execute '%s': %s", bg_argv[0], strerror( errno ) );
                _exit( 127 );
            }

            free( bg_argv );
        }

        fflush( stdout );
        fflush( stderr );
        pid = fork();

        if ( pid < 0 )
        {
            SOLOG( ERR, "fork() failed: %s", strerror( errno ) );

            if ( bg_pid > 0 )
            {
                kill( bg_pid, SIGTERM );
                waitpid( bg_pid, NULL, 0 );
            }

            free( argv );
            return EXIT_FAILURE;
        }

        if ( pid == 0 )
        {
            apply_env_posix( &cmd->env );
            execvp( argv[0], argv );
            SOLOG( ERR, "Failed to execute '%s': %s", argv[0], strerror( errno ) );
            _exit( 127 );
        }

        free( argv );

        {
            int status = 0;

            while ( waitpid( pid, &status, 0 ) < 0 )
            {
                if ( errno != EINTR )
                {
                    SOLOG( ERR, "waitpid() failed: %s", strerror( errno ) );

                    if ( bg_pid > 0 )
                    {
                        kill( bg_pid, SIGTERM );
                        waitpid( bg_pid, NULL, 0 );
                    }

                    return EXIT_FAILURE;
                }
            }

            if ( bg_pid > 0 )
            {
                int bg_status = 0;

                if ( waitpid( bg_pid, &bg_status, WNOHANG ) == 0 )
                {
                    kill( bg_pid, SIGTERM );
                    waitpid( bg_pid, &bg_status, 0 );
                }
            }

            if ( WIFEXITED( status ) )
            {
                return WEXITSTATUS( status );
            }

            if ( WIFSIGNALED( status ) )
            {
                return 128 + WTERMSIG( status );
            }

            return EXIT_FAILURE;
        }
    }
#endif
}
