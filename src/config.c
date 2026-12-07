#include "config.h"

#include "context.h"
#include "support/cc_include.h"
#include "support/solog.h"
#include "utils.h"

#include <dirent.h>

#include <stdlib.h>

/* Location of the global config file */
static string global_config_file( void )
{
    char const * conf_env;
    string config_dir;

    init( &config_dir );

#ifdef _WIN32
    conf_env = getenv( "APPDATA" );

    if ( conf_env && *conf_env )
    {
        push_fmt( &config_dir, conf_env );
    }
#else
    conf_env = getenv( "XDG_CONFIG_HOME" );

    if ( conf_env && *conf_env )
    {
        push_fmt( &config_dir, conf_env );
    }
    else
    {
        char const * home = getenv( "HOME" );

        if ( home && *home )
        {
            push_fmt( &config_dir, home, "/.config" );
        }
    }
#endif

    if ( size( &config_dir ) > 0 )
    {
        push_fmt( &config_dir, "/crosscc/config.ini" );
    }

    return config_dir;
}

/* Parse [...] */
static bool parse_section( string * line, string * section )
{
    /* End of section name */
    char * s = strchr( first( line ) + 1, ']' );
    char * p;

    if ( s == NULL )
    {
        SOLOG( ERR, "Unpaired '['" );
        return false;
    }

    /* Get whatever is after the ']' */
    p = ltrim( s + 1 );

    if ( *p == '\0' || *p == ';' || *p == '#' )
    {
        /* No text, or comment only after the ']' */
        clear( section );
        push_n( section, first( line ) + 1, (size_t)( s - first( line ) - 1 ) );
        ltrim_str( section );
        rtrim_str( section );
        SOLOG( TRACE, "Section '%s'", first( section ) );
    }
    else
    {
        SOLOG( ERR, "Excess text after section declaration" );
        return false;
    }

    return true;
}

/* Parse x = y */
static bool parse_key_value( string * line, string * section, map( string, string ) * settings )
{
    /* Pointing at the assignment */
    char * s = strpbrk( first( line ), ":=" );
    string key;
    string value;

    if ( s == NULL )
    {
        SOLOG( ERR, "'%s': No assignment", first( line ) );
        return false;
    }

    if ( s == first( line ) )
    {
        SOLOG( ERR, "'%s': Empty key", first( line ) );
        return false;
    }

    /* Splitting off key and value */
    *s++ = '\0';
    s = ltrim( s );

    /* Trimming key */
    rtrim( first( line ) );

    if ( *first( line ) == '\0' )
    {
        SOLOG( ERR, "'%s': Empty key", first( line ) );
        return false;
    }

    if ( *s == '"' || *s == '\'' )
    {
        /* Quoted value */
        char * p = strchr( s + 1, *s );

        if ( ! p )
        {
            SOLOG( ERR, "'%s': Unpaired '%c'", s, *s );
            return false;
        }

        /* Getting the quoted value (no quote escaping) */
        ++s;
        *p = '\0';

        p = ltrim( p + 1 );

        if ( *p && *p != ';' && *p != '#' )
        {
            SOLOG( ERR, "'%s': Excess text after quoted value", s );
            return false;
        }
    }
    else
    {
        char * p = s;

        while ( *p )
        {
            if ( *p == '#' || ( *p == ';' && ( p == s || *( p - 1 ) == ' ' || *( p - 1 ) == '\t' ) ) )
            {
                *p = '\0';
                break;
            }

            ++p;
        }

        rtrim( s );
    }

    init( &key );

    if ( size( section ) > 0 )
    {
        push_fmt( &key, first( section ), "." );
    }

    push_fmt( &key, first( line ) );

    init( &value );

    if ( *s )
    {
        push_fmt( &value, s );
    }

    SOLOG( TRACE, "Insert {%s}, {%s}", first( &key ), first( &value ) );

    if ( insert( settings, key, value ) == NULL )
    {
        cleanup( &key );
        cleanup( &value );
        return false;
    }

    return true;
}

/* Parse .ini file into target settings map */
static bool parse_into( char const * filename, map( string, string ) * settings )
{
    FILE * fh;
    int lineno = 0;
    int rc;
    string section;
    string line;
    bool ok = true;

    init( &section );
    init( &line );

    if ( ! filename || ! *filename || ( fh = fopen( filename, "r" ) ) == NULL )
    {
        SOLOG( ERR, "Could not read config file." );
        cleanup( &section );
        cleanup( &line );
        return false;
    }

    while ( ( rc = get_line( fh, &line, &lineno ) ) > 0 )
    {
        switch ( *first( &line ) )
        {
            case '#':
            case ';':
            case '\0':
                continue;
            case '[':
                if ( ! parse_section( &line, &section ) )
                {
                    SOLOG( ERR, "Malformed .ini file: '%s', line %d", filename, lineno );
                    ok = false;
                    goto end;
                }
                break;
            default:
                if ( ! parse_key_value( &line, &section, settings ) )
                {
                    SOLOG( ERR, "Malformed .ini file: '%s', line %d", filename, lineno );
                    ok = false;
                    goto end;
                }
                break;
        }
    }

    if ( rc < 0 )
    {
        ok = false;
    }

end:
    fclose( fh );
    cleanup( &section );
    cleanup( &line );
    return ok;
}

/* Parse .ini file into global context settings */
static void parse( char const * filename )
{
    if ( ! parse_into( filename, &g_ctx.settings ) )
    {
        exit( EXIT_FAILURE );
    }
}

/* Determine main .ini file, parse */
void load_ini( void )
{
    string ini_file;

    if ( size( &g_ctx.config ) > 0 )
    {
        init_clone( &ini_file, &g_ctx.config );
    }
    else if ( file_readable( "crosscc.ini" ) )
    {
        init( &ini_file );
        push_fmt( &ini_file, "crosscc.ini" );
    }
    else
    {
        ini_file = global_config_file();
    }

    if ( ! file_readable( first( &ini_file ) ) )
    {
        SOLOG( ERR, "Configuration file '%s' not found.", first( &ini_file ) );
        cleanup( &ini_file );
        exit( EXIT_FAILURE );
    }

    parse( first( &ini_file ) );
    cleanup( &ini_file );
}

void resolve_mode( void )
{
    string * mapped;

    if ( size( &g_ctx.mode ) == 0 )
    {
        SOLOG( ERR, "No mode specified." );
        exit( EXIT_FAILURE );
    }

    mapped = get_setting( "modes", first( &g_ctx.mode ) );

    if ( mapped == NULL || size( mapped ) == 0 )
    {
        SOLOG( ERR, "Invalid mode '%s'.", first( &g_ctx.mode ) );
        exit( EXIT_FAILURE );
    }

    clear( &g_ctx.mode );
    push_fmt( &g_ctx.mode, *mapped );
    SOLOG( TRACE, "Mapped mode to '%s'", first( &g_ctx.mode ) );
}

/* Parse target .ini file */
static bool load_target_ini_cb( string * dir, void * udata )
{
    string * ini_file = (string *)udata;
    string path;
    init( &path );

    if ( size( dir ) > 0 )
    {
        push_fmt( &path, *dir );

        if ( *last( &path ) != '/' && *last( &path ) != '\\' )
        {
            push( &path, '/' );
        }
    }

    push_fmt( &path, first( &g_ctx.target ), ".ini" );

    if ( file_readable( first( &path ) ) )
    {
        push_fmt( ini_file, path );
    }

    cleanup( &path );
    return size( ini_file ) == 0;
}

void load_target_ini( void )
{
    string inifiles;
    string ini_file;

    if ( size( &g_ctx.target ) > 0 )
    {
        init( &ini_file );

        inifiles = get_setting_expanded( "settings", "inifiles" );
        foreach( first( &inifiles ), ";", load_target_ini_cb, &ini_file );

        if ( size( &ini_file ) > 0 )
        {
            parse( first( &ini_file ) );
        }
        else
        {
            SOLOG( ERR, "'%s.ini' not found in any of '%s'.", first( &g_ctx.target ), first( &inifiles ) );
            cleanup( &ini_file );
            cleanup( &inifiles );
            exit( EXIT_FAILURE );
        }

        cleanup( &ini_file );
        cleanup( &inifiles );
    }
    else
    {
        SOLOG( ERR, "No target specified." );
        exit( EXIT_FAILURE );
    }
}

/* List all targets for which .ini files are available */
static bool list_targets_cb( string * dir, void * udata )
{
    map( string, string ) * targets = (map( string, string ) *)udata;
    DIR * d = opendir( first( dir ) );

    if ( d )
    {
        struct dirent * ent;
        string path;
        init( &path );

        while ( ( ent = readdir( d ) ) != NULL )
        {
            size_t nlen = strlen( ent->d_name );

            if ( nlen > 4 && strcmp( ent->d_name + nlen - 4, ".ini" ) == 0 )
            {
                clear( &path );

                if ( size( dir ) > 0 )
                {
                    push_fmt( &path, *dir );

                    if ( *last( &path ) != '/' && *last( &path ) != '\\' )
                    {
                        push( &path, '/' );
                    }
                }

                push_fmt( &path, ent->d_name );

                if ( file_readable( first( &path ) ) )
                {
                    string target;
                    init( &target );
                    push_n( &target, ent->d_name, nlen - 4 );

                    if ( get( targets, first( &target ) ) == NULL )
                    {
                        string val;
                        init_clone( &val, &path );

                        if ( insert( targets, target, val ) == NULL )
                        {
                            cleanup( &target );
                            cleanup( &val );
                        }
                    }
                    else
                    {
                        cleanup( &target );
                    }
                }
            }
        }

        cleanup( &path );
        closedir( d );
    }
    return true;
}

typedef struct
{
    string name;
    string description;
    string path;
} target_entry_t;

static int cmp_target_entry( void const * lhs, void const * rhs )
{
    target_entry_t * a = (target_entry_t *)lhs;
    target_entry_t * b = (target_entry_t *)rhs;
    int cmp = strcmp( first( &a->name ), first( &b->name ) );

    if ( cmp == 0 )
    {
        cmp = strcmp( first( &a->path ), first( &b->path ) );
    }

    return cmp;
}

void list_targets( void )
{
    map( string, string ) targets;
    vec( target_entry_t ) entries;
    string inifiles = get_setting_expanded( "settings", "inifiles" );
    size_t max_name_len = 0;

    init( &targets );
    init( &entries );
    foreach( first( &inifiles ), ";", list_targets_cb, &targets );
    erase( &targets, "crosscc" );
    erase( &targets, "config" );

    for_each( &targets, target, path )
    {
        map( string, string ) target_settings;
        string * name_val;
        string * desc_val;
        target_entry_t entry;

        init( &target_settings );

        if ( ! parse_into( first( path ), &target_settings ) )
        {
            SOLOG( WARN, "Skipping malformed target file '%s'", first( path ) );
            cleanup( &target_settings );
            continue;
        }

        name_val = get( &target_settings, "settings.name" );
        desc_val = get( &target_settings, "settings.description" );

        if ( name_val != NULL && size( name_val ) > 0 )
        {
            init_clone( &entry.name, name_val );
        }
        else
        {
            init_clone( &entry.name, target );
        }

        if ( desc_val != NULL && size( desc_val ) > 0 )
        {
            init_clone( &entry.description, desc_val );
        }
        else
        {
            init( &entry.description );
        }

        init_clone( &entry.path, path );

        if ( size( &entry.name ) > max_name_len )
        {
            max_name_len = size( &entry.name );
        }

        if ( push( &entries, entry ) == NULL )
        {
            cleanup( &entry.name );
            cleanup( &entry.description );
            cleanup( &entry.path );
        }

        cleanup( &target_settings );
    }

    if ( size( &entries ) > 1 )
    {
        qsort( first( &entries ), size( &entries ), sizeof( target_entry_t ), cmp_target_entry );
    }

    for_each( &entries, entry )
    {
        if ( size( &entry->description ) > 0 )
        {
            if ( g_ctx.verbose > 1 )
            {
                printf( "%-*s  %s (%s)\n", (int)max_name_len, first( &entry->name ), first( &entry->description ), first( &entry->path ) );
            }
            else
            {
                printf( "%-*s  %s\n", (int)max_name_len, first( &entry->name ), first( &entry->description ) );
            }
        }
        else
        {
            if ( g_ctx.verbose > 1 )
            {
                printf( "%s (%s)\n", first( &entry->name ), first( &entry->path ) );
            }
            else
            {
                printf( "%s\n", first( &entry->name ) );
            }
        }
    }

    for_each( &entries, entry )
    {
        cleanup( &entry->name );
        cleanup( &entry->description );
        cleanup( &entry->path );
    }

    cleanup( &entries );
    cleanup( &targets );
    cleanup( &inifiles );
}
