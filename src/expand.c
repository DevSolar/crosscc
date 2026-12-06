#include "expand.h"

#include "utils.h"
#include "support/solog.h"

#include <dirent.h>

#include <stdarg.h>
#include <stdlib.h>

void expand_args( string * input, strspan_t * span, va_list ap );
void expand_env( string * input, strspan_t * span );
void expand_latest( string * input, strspan_t * span );
void expand_default( string * input, strspan_t * span );
void replace_span( string * input, strspan_t * span, char const * rep, size_t rep_len );

#define MACRO_TYPES(X)        \
    X( STR_ARGS, "ARGS:" )    \
    X( STR_ARG, "ARG:" )      \
    X( STR_ENV, "ENV:" )      \
    X( STR_LATEST, "LATEST" )

typedef enum
{
    STR_NO_MACRO = 0,
    STR_DEFAULT,
#define AS_ENUM( name, prefix ) name,
    MACRO_TYPES( AS_ENUM )
#undef AS_ENUM
} macro_type_t;

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wpadded"
typedef struct
{
    const char * prefix;
    size_t len;
    macro_type_t type;
} macro_type_map_t;
#pragma clang diagnostic pop

static const macro_type_map_t macro_type_map[] =
{
    { NULL, 0, STR_NO_MACRO },
    { NULL, 0, STR_DEFAULT },
#define AS_TABLE_ENTRY( name, prefix ) { prefix, sizeof( prefix ) - 1, name },
    MACRO_TYPES( AS_TABLE_ENTRY )
#undef AS_TABLE_ENTRY
};

#define macro_type_map_size ( sizeof( macro_type_map ) / sizeof( macro_type_map[0] ) )

static macro_type_t get_macro_type( strspan_t span )
{
    for ( size_t i = STR_DEFAULT + 1; i < macro_type_map_size; ++i )
    {
        if ( macro_type_map[i].prefix &&
             strncmp( span.begin + 1, macro_type_map[i].prefix, macro_type_map[i].len ) == 0 )
        {
            return macro_type_map[i].type;
        }
    }

    return STR_DEFAULT;
}

int expand( string * input, ... )
{
    int rc;
    va_list ap;
    va_start( ap, input );
    rc = vexpand( input, ap );
    va_end( ap );
    return rc;
}

#define MAX_EXPAND_PASSES 32

int vexpand( string * input, va_list ap )
{
    strspan_t span;
    bool resolve_latest = false;
    int passes = 0;

    if ( ! input || size( input ) == 0 || ! first( input ) )
    {
        return 0;
    }

    for (;;)
    {
        int replacements = 0;
        bool saw_latest = false;

        if ( ++passes > MAX_EXPAND_PASSES )
        {
            SOLOG( ERR, "Macro expansion exceeded %d passes (possible cyclic reference in '%s')", MAX_EXPAND_PASSES, first( input ) );
            return -1;
        }

        span = (strspan_t){ NULL, first( input ) };

        while ( *span.end != '\0' )
        {
            macro_type_t macro_type = STR_NO_MACRO;

            switch ( *span.end )
            {
                case '{':
                    span.begin = span.end;
                    break;
                case '}':
                    if ( span.begin != NULL )
                    {
                        macro_type = get_macro_type( span );
                    }
                    break;
                default:
                    break;
            }

            ++span.end;

            switch ( macro_type )
            {
                case STR_ENV:
                    expand_env( input, &span );
                    ++replacements;
                    break;
                case STR_ARGS:
                case STR_ARG:
                {
                    va_list ap_copy;
                    va_copy( ap_copy, ap );
                    expand_args( input, &span, ap_copy );
                    va_end( ap_copy );
                    ++replacements;
                    break;
                }
                case STR_LATEST:
                    if ( resolve_latest )
                    {
                        expand_latest( input, &span );
                    }
                    else
                    {
                        saw_latest = true;
                        span.begin = NULL;
                    }
                    break;
                case STR_DEFAULT:
                    expand_default( input, &span );
                    ++replacements;
                    break;
                case STR_NO_MACRO:
                    break;
                default:
                    SOLOG( ERR, "Internal error: Unimplemented macro type." );
                    span.begin = NULL;
                    break;
            }
        }

        if ( resolve_latest )
        {
            break;
        }

        if ( replacements == 0 )
        {
            if ( ! saw_latest )
            {
                break;
            }

            resolve_latest = true;
        }
    }

    return 0;
}

/* Helper function actually doing the string replacement and span recalc */
void replace_span( string * input, strspan_t * span, char const * rep, size_t rep_len )
{
    size_t offset = (size_t)( span->begin - first( input ) );
    size_t span_len = (size_t)( span->end - span->begin );

    erase_n( input, offset, span_len );

    if ( rep != NULL && rep_len > 0 )
    {
        insert_n( input, offset, rep, rep_len );
    }

    span->begin = NULL;
    span->end = first( input ) + offset + ( rep != NULL ? rep_len : 0 );
}

void expand_args( string * input, strspan_t * span, va_list ap )
{
    char const * val = NULL;
    size_t prefix_len = macro_type_map[ STR_ARGS ].len;

    if ( ! input || ! span || ! span->begin || ! span->end || span->begin >= span->end )
    {
        return;
    }

    if ( strncmp( span->begin + 1, macro_type_map[ STR_ARG ].prefix, macro_type_map[ STR_ARG ].len ) == 0 )
    {
        prefix_len = macro_type_map[ STR_ARG ].len;
    }

    if ( span->end > span->begin + 1 + prefix_len + 1 )
    {
        char * endp = NULL;
        long arg_num = strtol( span->begin + 1 + prefix_len, &endp, 10 );

        if ( arg_num > 0 && endp == span->end - 1 )
        {
            long i;

            for ( i = 1; i <= arg_num; ++i )
            {
                val = va_arg( ap, char const * );
            }

            SOLOG( TRACE, "Expanded {ARGS:%ld} -> '%s'", arg_num, val ? val : "(null)" );
        }
    }

    replace_span( input, span, val, val ? strlen( val ) : 0 );
}

void expand_env( string * input, strspan_t * span )
{
    char const * val = NULL;
    size_t const prefix_len = macro_type_map[ STR_ENV ].len;

    if ( ! input || ! span || ! span->begin || ! span->end || span->begin >= span->end )
    {
        return;
    }

    if ( span->end > span->begin + 1 + prefix_len + 1 )
    {
        char const * var_start = span->begin + 1 + prefix_len;
        size_t const var_len = (size_t)( (span->end - 1) - var_start );

        string envvar;
        init( &envvar );
        push_n( &envvar, var_start, var_len );

        if ( strchr( first( &envvar ), '=' ) == NULL )
        {
            val = getenv( first( &envvar ) );

            if ( val == NULL || *val == '\0' )
            {
                string * cfg_val = get_setting( "env", first( &envvar ) );

                if ( cfg_val != NULL && size( cfg_val ) > 0 )
                {
                    val = first( cfg_val );
                }
                else
                {
                    val = NULL;
                }
            }
        }

        SOLOG( TRACE, "Expanded {ENV:%s} -> '%s'", first( &envvar ), val ? val : "(null)" );

        if ( val == NULL &&
             span->end < end( input ) &&
             ( *span->end == '/' || *span->end == '\\' ) &&
             ( span->begin == first( input ) || strchr( ";: \t=", *( span->begin - 1 ) ) != NULL ) )
        {
            strspan_t erase_span = { span->begin, span->end };

            SOLOG( WARN, "Environment variable '%s' is unset or empty; dropping path segment to avoid root path", first( &envvar ) );

            while ( erase_span.end < end( input ) && strchr( "; \t", *erase_span.end ) == NULL )
            {
                ++erase_span.end;
            }

            if ( erase_span.end < end( input ) && *erase_span.end == ';' )
            {
                ++erase_span.end;
            }
            else if ( erase_span.begin > first( input ) && *( erase_span.begin - 1 ) == ';' )
            {
                --erase_span.begin;
            }

            cleanup( &envvar );
            *span = erase_span;
            replace_span( input, span, "", 0 );
            return;
        }

        cleanup( &envvar );
    }

    replace_span( input, span, val, val ? strlen( val ) : 0 );
}

void expand_latest( string * input, strspan_t * span )
{
    size_t const prefix_len = macro_type_map[ STR_LATEST ].len;

    if ( ! input || ! span || ! span->begin || ! span->end || span->begin >= span->end )
    {
        return;
    }

    if ( span->end == span->begin + 1 + prefix_len + 1 )
    {
        strspan_t prefix = { first( input ), span->begin };
        char const * tok_end = strpbrk( span->end, " \t\"';" );
        strspan_t suffix = { span->end, tok_end ? tok_end : end( input ) };
        strspan_t dirpath;
        strspan_t candidate_prefix;
        char const * cand_suf_end = strpbrk( suffix.begin, "\\/ \t\"';" );
        strspan_t candidate_suffix = { suffix.begin, ( cand_suf_end && cand_suf_end < suffix.end ) ? cand_suf_end : suffix.end };
        strspan_t path_suffix;
        size_t dirpath_len, candidate_prefix_len, candidate_suffix_len;
        DIR * dir;
        string buf;
        string latest;
        init( &buf );
        init( &latest );

        /* Find token start (after whitespace, quotes, '=', or ';') and strip -I/-L/-B flag prefix */
        {
            char const * tok_start = strrpbrk( &prefix, " \t\"'=;" );
            prefix.begin = tok_start ? tok_start + 1 : first( input );

            if ( prefix.end - prefix.begin >= 2 &&
                 prefix.begin[0] == '-' &&
                 ( prefix.begin[1] == 'I' || prefix.begin[1] == 'L' || prefix.begin[1] == 'B' ) )
            {
                prefix.begin += 2;
            }
        }

        dirpath = (strspan_t){ prefix.begin, strrpbrk( &prefix, "\\/" ) };
        dirpath.end = dirpath.end ? dirpath.end + 1 : dirpath.begin;
        dirpath_len = (size_t)( dirpath.end - dirpath.begin );

        candidate_prefix = (strspan_t){ dirpath.end, prefix.end };
        candidate_prefix_len = (size_t)( candidate_prefix.end - candidate_prefix.begin );

        candidate_suffix_len = (size_t)( candidate_suffix.end - candidate_suffix.begin );

        path_suffix = (strspan_t){ candidate_suffix.end, suffix.end };

        push_n( &buf, dirpath.begin, dirpath_len );

        if ( size( &buf ) == 0 )
        {
            push_fmt( &buf, "." );
        }

        dir = opendir( first( &buf ) );

        if ( dir )
        {
            struct dirent * entry;
            string version;
            init( &version );

            while ( ( entry = readdir( dir ) ) )
            {
                size_t d_name_len = strlen( entry->d_name );

                if ( ( d_name_len == 1 && entry->d_name[0] == '.' ) || ( d_name_len == 2 && entry->d_name[0] == '.' && entry->d_name[1] == '.' ) )
                {
                    continue;
                }

                if ( d_name_len >= candidate_prefix_len + candidate_suffix_len &&
                     strncmp( entry->d_name, candidate_prefix.begin, candidate_prefix_len ) == 0 &&
                     strncmp( entry->d_name + d_name_len - candidate_suffix_len, candidate_suffix.begin, candidate_suffix_len ) == 0 )
                {
                    clear( &buf );
                    push_n( &buf, dirpath.begin, dirpath_len );
                    push_fmt( &buf, entry->d_name );
                    push_n( &buf, path_suffix.begin, (size_t)( path_suffix.end - path_suffix.begin ) );

                    if ( file_readable( first( &buf ) ) || dir_readable( first( &buf ) ) )
                    {
                        push_n( &version, entry->d_name + candidate_prefix_len, d_name_len - candidate_prefix_len - candidate_suffix_len );

                        if ( size( &latest ) == 0 )
                        {
                            push_fmt( &latest, first( &version ) );
                        }
                        else if ( strvicmp( first( &version ), first( &latest ) ) > 0 )
                        {
                            clear( &latest );
                            push_fmt( &latest, first( &version ) );
                        }

                        clear( &version );
                    }
                }
            }

            cleanup( &version );
            closedir( dir );
        }

        replace_span( input, span, size( &latest ) > 0 ? first( &latest ) : NULL, size( &latest ) );
        cleanup( &latest );
        cleanup( &buf );
    }
}

void expand_default( string * input, strspan_t * span )
{
    char const * val = NULL;
    size_t const prefix_len = macro_type_map[ STR_DEFAULT ].len;

    if ( ! input || ! span || ! span->begin || ! span->end || span->begin >= span->end )
    {
        return;
    }

    if ( span->end > span->begin + 1 + prefix_len + 1 )
    {
        char const * var_start = span->begin + 1 + prefix_len;
        size_t const var_len = (size_t)( (span->end - 1) - var_start );

        string var;
        init( &var );
        push_n( &var, var_start, var_len );

        if ( strchr( first( &var ), '=' ) == NULL )
        {
            string * setting = get_setting( NULL, first( &var ) );

            if ( setting != NULL )
            {
                val = first( setting );
            }
        }

        SOLOG( TRACE, "Expanded {%s} -> '%s'", first( &var ), val ? val : "(null)" );
        cleanup( &var );
    }

    replace_span( input, span, val, val ? strlen( val ) : 0 );
}
