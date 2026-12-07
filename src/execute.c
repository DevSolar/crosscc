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
#else
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

static void print_dryrun( cmdline_t * cmd )
{
    string line;
    size_t i;

    init( &line );

    for ( i = 0; i < size( &cmd->env ); ++i )
    {
        string * e = get( &cmd->env, i );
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

    for ( i = 0; i < size( &cmd->args ); ++i )
    {
        string * a = get( &cmd->args, i );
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

    SOLOG( INFO, "[dryrun]%s", first( &line ) );
    cleanup( &line );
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

int execute_cmdline( cmdline_t * cmd )
{
    size_t argc;
    char ** argv;
    size_t i;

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

    argc = size( &cmd->args );
    argv = malloc( ( argc + 1 ) * sizeof( char * ) );

    if ( ! argv )
    {
        SOLOG( ERR, "Out of memory allocating argv." );
        return EXIT_FAILURE;
    }

    for ( i = 0; i < argc; ++i )
    {
        string * arg = get( &cmd->args, i );
        argv[i] = first( arg );
    }

    argv[argc] = NULL;

    if ( solog_config.level <= SOLOG_LVL_DEBUG )
    {
        for ( i = 0; i < size( &cmd->env ); ++i )
        {
            string * e = get( &cmd->env, i );
            SOLOG( DEBUG, "env[%zu] = '%s'", i, first( e ) );
        }

        for ( i = 0; i < argc; ++i )
        {
            SOLOG( DEBUG, "argv[%zu] = '%s'", i, argv[i] );
        }
    }

#ifdef _WIN32
    apply_env_win32( &cmd->env );
    {
        char const * prog = argv[0];
        vec( string ) quoted;
        intptr_t rc;

        init( &quoted );

        for ( i = 0; i < argc; ++i )
        {
            string q;
            init( &q );
            quote_arg_win32( &q, argv[i] );
            push( &quoted, q );
        }

        for ( i = 0; i < argc; ++i )
        {
            string * q = get( &quoted, i );
            argv[i] = first( q );
        }

        rc = _spawnvp( _P_WAIT, prog, (char const * const *)argv );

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
        pid_t pid;

        fflush( stdout );
        fflush( stderr );
        pid = fork();

        if ( pid < 0 )
        {
            SOLOG( ERR, "fork() failed: %s", strerror( errno ) );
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
                    return EXIT_FAILURE;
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
