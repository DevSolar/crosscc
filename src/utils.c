#include "utils.h"

#include "context.h"
#include "expand.h"
#include "support/solog.h"

#include <sys/stat.h>

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define stat _stat
#endif

int stricmp( char const * lhs, char const * rhs )
{
    SOLOG( TRACE, "stricmp( \"%s\", \"%s\" )", lhs ? lhs : "(null)", rhs ? rhs : "(null)" );

    if ( ! lhs || ! rhs )
    {
        SOLOG( WARN, "stricmp called with NULL pointer (lhs=%p, rhs=%p)", (void *)lhs, (void *)rhs );
    }

    while ( *lhs && ( tolower( (unsigned char)*lhs ) == tolower( (unsigned char)*rhs ) ) )
    {
        ++lhs;
        ++rhs;
    }

    return (unsigned char)tolower( (unsigned char)*lhs ) - (unsigned char)tolower( (unsigned char)*rhs );
}

int strnicmp( char const * lhs, char const * rhs, size_t n )
{
    SOLOG( TRACE, "strnicmp( \"%s\", \"%s\", %zu )", lhs ? lhs : "(null)", rhs ? rhs : "(null)", n );

    if ( ! lhs || ! rhs )
    {
        SOLOG( WARN, "strnicmp called with NULL pointer (lhs=%p, rhs=%p)", (void *)lhs, (void *)rhs );
    }

    while ( n && *lhs && ( tolower( (unsigned char)*lhs ) == tolower( (unsigned char)*rhs ) ) )
    {
        ++lhs;
        ++rhs;
        --n;
    }

    if ( n == 0 )
    {
        return 0;
    }
    else
    {
        return (unsigned char)tolower( (unsigned char)*lhs ) - (unsigned char)tolower( (unsigned char)*rhs );
    }
}

int strvicmp( char const * lhs, char const * rhs )
{
    SOLOG( TRACE, "strvicmp( \"%s\", \"%s\" )", lhs ? lhs : "(null)", rhs ? rhs : "(null)" );

    if ( ! lhs || ! rhs )
    {
        SOLOG( WARN, "strvicmp called with NULL pointer (lhs=%p, rhs=%p)", (void *)lhs, (void *)rhs );
    }

    for (;;)
    {
        while ( *lhs && ( tolower( (unsigned char)*lhs ) == tolower( (unsigned char)*rhs ) ) && ! isdigit( (unsigned char)*lhs ) )
        {
            ++lhs;
            ++rhs;
        }

        if ( isdigit( (unsigned char)*lhs ) && isdigit( (unsigned char)*rhs ) )
        {
            long lhv = strtol( lhs, (char **)&lhs, 10 );
            long rhv = strtol( rhs, (char **)&rhs, 10 );

            if ( lhv != rhv )
            {
                return ( lhv > rhv ) ? 1 : -1;
            }
        }
        else
        {
            return (unsigned char)tolower( (unsigned char)*lhs ) - (unsigned char)tolower( (unsigned char)*rhs );
        }
    }
}

static bool str_ends_with_impl( string const * str, char const * suffix, bool ci )
{
    size_t slen;
    size_t flen;
    char const * tail;

    if ( ! str || ! suffix )
    {
        return false;
    }

    slen = size( str );
    flen = strlen( suffix );

    if ( slen < flen )
    {
        return false;
    }

    tail = first( str ) + slen - flen;
    return ci ? ( stricmp( tail, suffix ) == 0 ) : ( strcmp( tail, suffix ) == 0 );
}

bool str_eq( string const * str, char const * rhs )
{
    if ( ! str || ! rhs )
    {
        return false;
    }

    return strcmp( first( str ), rhs ) == 0;
}

bool str_starts_with( string const * str, char const * prefix )
{
    size_t plen;

    if ( ! str || ! prefix )
    {
        return false;
    }

    plen = strlen( prefix );
    return size( str ) >= plen && strncmp( first( str ), prefix, plen ) == 0;
}

bool str_ends_with( string const * str, char const * suffix )
{
    return str_ends_with_impl( str, suffix, false );
}

bool str_ends_with_ci( string const * str, char const * suffix )
{
    return str_ends_with_impl( str, suffix, true );
}

char const * strrpbrk( strspan_t * span, char const * c )
{
    SOLOG( TRACE, "strrpbrk( %p, \"%s\" )", (void *)span, c ? c : "(null)" );

    if ( ! span || ! c )
    {
        SOLOG( WARN, "strrpbrk called with NULL argument (span=%p, c=%p)", (void *)span, (void *)c );
    }

    if ( span && span->begin && span->end && c && *c && ( span->end > span->begin ) )
    {
        char const * p = span->end - 1;

        while ( p >= span->begin )
        {
            if ( ( *p != '\0' ) && ( strchr( c, *p ) != NULL ) )
            {
                SOLOG( TRACE, "strrpbrk(...) -> %p", (void const *)p );
                return p;
            }

            --p;
        }
    }

    SOLOG( TRACE, "strrpbrk(...) -> NULL" );
    return NULL;
}

long spantol( strspan_t * span, char const ** endp )
{
    char const * p;
    char const * end;
    long rc = 0;
    long const limval = LONG_MAX / 10;
    int const limdigit = (int)( LONG_MAX % 10 );
    int digit = -1;

    SOLOG( TRACE, "spantol( %p, %p )", (void *)span, (void *)endp );

    if ( ! span || ! span->begin || ! span->end )
    {
        SOLOG( WARN, "spantol called with NULL argument (span=%p)", (void *)span );

        if ( endp != NULL )
        {
            *endp = ( span && span->begin ) ? span->begin : NULL;
        }

        return 0;
    }

    if ( span->begin > span->end )
    {
        SOLOG( WARN, "spantol called with invalid span (begin > end)" );

        if ( endp != NULL )
        {
            *endp = span->begin;
        }

        return 0;
    }

    p = span->begin;
    end = span->end;

    while ( ( p < end ) && isdigit( (unsigned char)*p ) )
    {
        digit = *p - '0';

        if ( ( rc < limval ) || ( ( rc == limval ) && ( digit <= limdigit ) ) )
        {
            rc = rc * 10 + digit;
            ++p;
        }
        else
        {
            errno = ERANGE;

            while ( ( p < end ) && isdigit( (unsigned char)*p ) )
            {
                ++p;
            }

            rc = LONG_MAX;
            break;
        }
    }

    if ( digit == -1 )
    {
        if ( endp != NULL )
        {
            *endp = span->begin;
        }

        return 0;
    }

    if ( endp != NULL )
    {
        *endp = p;
    }

    SOLOG( TRACE, "spantol(...) -> %ld", rc );
    return rc;
}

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

void rtrim_str( string * str )
{
    SOLOG( TRACE, "rtrim_str( \"%s\" )", str ? ( size( str ) > 0 ? first( str ) : "" ) : "(null)" );

    if ( str )
    {
        while ( size( str ) > 0 && isspace( (unsigned char)( *last( str ) ) ) )
        {
            erase( str, size( str ) - 1 );
        }
    }
}

char const * ltrim( char const * s )
{
    SOLOG( TRACE, "ltrim( \"%s\" )", s ? s : "(null)" );

    if ( s && *s )
    {
        while ( isspace( (unsigned char)*s ) )
        {
            ++s;
        }
    }

    return s;
}

void ltrim_str( string * str )
{
    SOLOG( TRACE, "ltrim_str( \"%s\" )", str ? ( size( str ) > 0 ? first( str ) : "" ) : "(null)" );

    if ( str && size( str ) > 0 )
    {
        char const * s = ltrim( first( str ) );
        size_t n = (size_t)( s - first( str ) );

        if ( n > 0 )
        {
            erase_n( str, 0, n );
        }
    }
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

int foreach( char const * list, char const * delims, bool (*callback)( string *, void * ), void * userdata )
{
    int count = 0;

    SOLOG( TRACE, "foreach( \"%s\", \"%s\", ... )", list ? list : "(null)", delims ? delims : "(null)" );

    if ( ! callback )
    {
        SOLOG( ERR, "foreach() called with (null) callback" );
        return -1;
    }

    if ( list && *list )
    {
        strspan_t span = { list, NULL };

        if ( ! delims )
        {
            SOLOG( ERR, "foreach() called with (null) delimiter list" );
            return -1;
        }

        while ( *span.begin )
        {
            /* skip leading delimiters */
            while ( *span.begin && strchr( delims, *span.begin ) != NULL )
            {
                ++span.begin;
            }

            if ( ! *span.begin )
            {
                break;
            }

            if ( *span.begin == '\'' || *span.begin == '"' )
            {
                /* quoted, loop till end quote */
                span.end = span.begin + 1;

                while ( *span.end && *span.end != *span.begin )
                {
                    ++span.end;
                }

                if ( *span.end )
                {
                    string token;
                    init( &token );
                    push_n( &token, span.begin + 1, (size_t)( span.end - span.begin ) - 1 );
                    span.begin = span.end + 1;

                    if ( strchr( delims, *span.begin ) == NULL )
                    {
                        SOLOG( ERR, "Partially quoted token in foreach(), token '%s'", first( &token ) );
                        cleanup( &token );
                        return -1;
                    }
                    else
                    {
                        bool cb_result;
                        SOLOG( TRACE, "foreach parsed quoted token '%s'", first( &token ) );
                        cb_result = callback( &token, userdata );
                        ++count;
                        cleanup( &token );

                        if ( ! cb_result )
                        {
                            SOLOG( TRACE, "callback returned false, breaking loop" );
                            break;
                        }
                    }
                }
                else
                {
                    SOLOG( ERR, "Unmatched quotes in foreach(), token %.*s", (int)( span.end - span.begin ) + 1, span.begin );
                    return -1;
                }
            }
            else
            {
                string token;
                bool cb_result;
                char quote = '\0';

                /* unquoted start (supporting mid-token quotes), loop till next delimiter */
                init( &token );
                span.end = span.begin;

                while ( *span.end )
                {
                    if ( quote != '\0' )
                    {
                        if ( *span.end == quote )
                        {
                            quote = '\0';
                        }
                        else
                        {
                            push( &token, *span.end );
                        }
                    }
                    else if ( *span.end == '\'' || *span.end == '"' )
                    {
                        quote = *span.end;
                    }
                    else if ( strchr( delims, *span.end ) != NULL )
                    {
                        break;
                    }
                    else
                    {
                        push( &token, *span.end );
                    }

                    ++span.end;
                }

                if ( quote != '\0' )
                {
                    SOLOG( ERR, "Unmatched quotes in foreach(), token '%s'", first( &token ) );
                    cleanup( &token );
                    return -1;
                }

                span.begin = span.end;
                SOLOG( TRACE, "foreach parsed token '%s'", first( &token ) );
                cb_result = callback( &token, userdata );
                ++count;
                cleanup( &token );

                if ( ! cb_result )
                {
                    SOLOG( TRACE, "callback returned false, breaking loop" );
                    break;
                }
            }
        }
    }
    else
    {
        SOLOG( TRACE, "foreach() list is empty or NULL" );
    }

    SOLOG( TRACE, "foreach() -> %d tokens processed", count );
    return count;
}

#ifdef _WIN32
static bool file_readable_exe( string * path )
{
    if ( file_readable( first( path ) ) )
    {
        return true;
    }

    if ( size( path ) < 4 || stricmp( first( path ) + size( path ) - 4, ".exe" ) != 0 )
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

string * get_setting( char const * section, char const * key )
{
    string * value = NULL;

    if ( ( section && *section ) || ( key && *key ) )
    {
        string full_key;
        init( &full_key );

        if ( section && *section )
        {
            push_fmt( &full_key, section );

            if ( key && *key )
            {
                push_fmt( &full_key, "." );
            }
        }

        if ( key && *key )
        {
            push_fmt( &full_key, key );
        }

        value = get( &g_ctx.settings, first( &full_key ) );
        cleanup( &full_key );
    }

    return value;
}

string get_setting_expanded( char const * section, char const * key, ... )
{
    string * val_ref;
    string value;
    init( &value );

    if ( ( val_ref = get_setting( section, key ) ) && size( val_ref ) > 0 )
    {
        va_list ap;
        push_fmt( &value, first( val_ref ) );
        va_start( ap, key );
        vexpand( &value, ap );
        va_end( ap );
    }

    return value;
}
