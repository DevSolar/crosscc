#include "filesystem.h"

#include "utils.h"
#include "support/solog.h"

#include <sys/stat.h>

#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define stat _stat
#endif

bool file_readable( char const * filename )
{
    SOLOG( TRACE, "file_readable( \"%s\" )", filename ? filename : "(null)" );

    if ( filename && *filename )
    {
        struct stat st;

        if ( ! stat( filename, &st ) )
        {
            bool readable = S_ISREG( st.st_mode ) && ( st.st_mode & S_IRUSR );
            SOLOG( TRACE, "file_readable( \"%s\" ) -> %s", filename, readable ? "true" : "false" );
            return readable;
        }

        SOLOG( TRACE, "stat( \"%s\" ) failed: %s", filename, strerror( errno ) );
    }

    SOLOG( TRACE, "file_readable( \"%s\" ) -> false", filename ? filename : "(null)" );
    return false;
}

bool dir_readable( char const * dirname )
{
    SOLOG( TRACE, "dir_readable( \"%s\" )", dirname ? dirname : "(null)" );

    if ( dirname && *dirname )
    {
        struct stat st;

        if ( ! stat( dirname, &st ) )
        {
            bool readable = S_ISDIR( st.st_mode ) && ( st.st_mode & S_IRUSR );
            SOLOG( TRACE, "dir_readable( \"%s\" ) -> %s", dirname, readable ? "true" : "false" );
            return readable;
        }

        SOLOG( TRACE, "stat( \"%s\" ) failed: %s", dirname, strerror( errno ) );
    }

    SOLOG( TRACE, "dir_readable( \"%s\" ) -> false", dirname ? dirname : "(null)" );
    return false;
}

void path_join( string * path, char const * part )
{
    if ( ! path || ! part || ! *part )
    {
        return;
    }

    if ( size( path ) > 0 )
    {
        char end_ch = *last( path );
        bool has_sep = ( end_ch == '/' || end_ch == '\\' );
        bool part_sep = ( *part == '/' || *part == '\\' );

        if ( has_sep && part_sep )
        {
            ++part;
        }
        else if ( ! has_sep && ! part_sep )
        {
            push( path, '/' );
        }
    }

    push_fmt( path, part );
}

int get_line( FILE * fh, string * line, int * lineno )
{
    char buf[ 256 ];
    bool continued = false;

    SOLOG( TRACE, "get_line(...)" );

    if ( fh == NULL || line == NULL || lineno == NULL )
    {
        SOLOG( WARN, "get_line() called with invalid NULL argument (fh=%p, line=%p, lineno=%p)",
               (void *)fh, (void *)line, (void *)lineno );
        return -1;
    }

    if ( *lineno == INT_MAX )
    {
        SOLOG( WARN, "get_line() lineno counter reached INT_MAX" );
        return -1;
    }

    clear( line );

    for (;;)
    {
        char * p = fgets( buf, sizeof( buf ), fh );

        if ( p == NULL && size( line ) == 0 )
        {
            if ( ferror( fh ) )
            {
                SOLOG( ERR, "Read error: %s", strerror( errno ) );
                return -1;
            }

            SOLOG( TRACE, "end of file" );
            return 0;
        }

        if ( p != NULL )
        {
            size_t len = strlen( buf );
            bool eol = ( len > 0 ) && ( buf[ len - 1 ] == '\n' );

            if ( eol )
            {
                buf[ --len ] = '\0';
            }

            if ( continued )
            {
                char const * trimmed = ltrim( buf );

                if ( *trimmed )
                {
                    SOLOG( TRACE, "Read continued line, adding a space where the \"\\\\n\" was" );
                    continued = false;
                    push_fmt( line, " ", trimmed );
                }
                else if ( eol )
                {
                    continued = false;
                }
            }
            else
            {
                push_fmt( line, buf );
            }

            if ( ! eol )
            {
                SOLOG( TRACE, "Read long line, continue" );
                continue;
            }
        }

        ++*lineno;
        SOLOG( TRACE, "Completed line #%d", *lineno );
        rtrim_str( line );

        if ( size( line ) && ( *last( line ) == '\\' ) )
        {
            SOLOG( TRACE, "Line backslash-continued" );
            continued = true;
            erase( line, size( line ) - 1 );
            rtrim_str( line );

            if ( p != NULL )
            {
                continue;
            }
        }

        ltrim_str( line );
        return *lineno;
    }
}

#ifdef _WIN32
static bool file_readable_exe( string * path )
{
    if ( file_readable( first( path ) ) )
    {
        return true;
    }

    if ( ! str_ends_with_ci( path, ".exe" ) )
    {
        push_fmt( path, ".exe" );

        if ( file_readable( first( path ) ) )
        {
            return true;
        }

        erase_n( path, size( path ) - 4, 4 );
    }

    return false;
}
#endif

/* Context structure for foreach callback in find_first */
typedef struct
{
    char const * subpath;
    string * result;
} find_first_cb_t;

/* Callback function invoked by foreach for each directory component in envvar list */
static bool find_first_cb( string * dir_token, void * udata )
{
    find_first_cb_t * ctx = (find_first_cb_t *)udata;
    string path;
    init( &path );

    /* Environment variable */
    if ( dir_token && size( dir_token ) > 0 )
    {
        push_fmt( &path, first( dir_token ) );
    }

    /* Verbatim path */
    path_join( &path, ctx->subpath );

    SOLOG( TRACE, "find_first_cb testing path: \"%s\"", first( &path ) );

    /* Test */
#ifdef _WIN32
    if ( file_readable_exe( &path ) )
#else
    if ( file_readable( first( &path ) ) )
#endif
    {
        SOLOG( DEBUG, "find_first_cb matched readable file: \"%s\"", first( &path ) );
        push_fmt( ctx->result, first( &path ) );
    }
    else
    {
        SOLOG( TRACE, "find_first_cb path not readable: \"%s\"", first( &path ) );
    }

    cleanup( &path );
    return size( ctx->result ) == 0;
}

string find_first( vec( candidate_t ) candidates )
{
    string result;
    init( &result );

    SOLOG( TRACE, "find_first( %zu candidates )", size( &candidates ) );

    /* Iterate through candidate_t list */
    for_each( &candidates, candidate )
    {
        if ( candidate->env && *candidate->env )
        {
            /* Candidate has an environment variable specified */
            char const * envvar = getenv( candidate->env );

            SOLOG( DEBUG, "find_first checking envvar '%s' (value: '%s') with subpath '%s'",
                   candidate->env, envvar ? envvar : "(null)", candidate->path ? candidate->path : "" );

            if ( envvar && *envvar )
            {
                /* Environment variable exists and is non-empty:
                 * Use foreach() to split envvar by path delimiter and invoke find_first_cb.
                 */
                find_first_cb_t ctx = { candidate->path, &result };

#ifdef _WIN32
                foreach( envvar, ";", find_first_cb, &ctx );
#else
                foreach( envvar, ":", find_first_cb, &ctx );
#endif

                if ( size( ctx.result ) > 0 )
                {
                    SOLOG( DEBUG, "find_first candidate '%s' resolved to: \"%s\"", candidate->env, first( &result ) );
                    break;
                }
            }
            else
            {
                SOLOG( DEBUG, "find_first envvar '%s' is not set or empty, skipping candidate", candidate->env );
            }
        }
        else if ( candidate->path && *candidate->path )
        {
            SOLOG( DEBUG, "find_first checking verbatim path '%s'", candidate->path );

            /* No environment variable: Check candidate->path directly. */
#ifdef _WIN32
            {
                string path;
                init( &path );
                push_fmt( &path, candidate->path );

                if ( file_readable_exe( &path ) )
                {
                    SOLOG( DEBUG, "find_first verbatim path matched: \"%s\"", first( &path ) );
                    push_fmt( &result, first( &path ) );
                    cleanup( &path );
                    break;
                }

                cleanup( &path );
            }
#else
            if ( file_readable( candidate->path ) )
            {
                SOLOG( DEBUG, "find_first verbatim path matched: \"%s\"", candidate->path );
                push_fmt( &result, candidate->path );
                break;
            }
#endif
        }
        else
        {
            SOLOG( WARN, "find_first encountered candidate with neither envvar nor path" );
        }
    }

    if ( size( &result ) == 0 )
    {
        SOLOG( DEBUG, "find_first found no matching candidate" );
    }

    SOLOG( TRACE, "find_first(...) -> \"%s\"", first( &result ) );
    return result;
}
