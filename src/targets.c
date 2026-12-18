#include "targets.h"

#include "config.h"
#include "context.h"
#include "filesystem.h"
#include "support/cc_include.h"
#include "support/solog.h"
#include "utils.h"

#include <dirent.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* List all targets for which .ini files are available */
static bool list_targets_cb( string * dir, void * udata )
{
    map( string, string ) * targets = (map( string, string ) *)udata;
    DIR * d = opendir( first( dir ) );

    if ( d )
    {
        struct dirent * ent;
        string name;
        string path;
        init( &name );
        init( &path );

        while ( ( ent = readdir( d ) ) != NULL )
        {
            clear( &name );
            push_fmt( &name, ent->d_name );

            if ( size( &name ) > 4 && str_ends_with( &name, ".ini" ) )
            {
                clear( &path );

                if ( size( dir ) > 0 )
                {
                    push_fmt( &path, *dir );
                }

                path_join( &path, first( &name ) );

                if ( file_readable( first( &path ) ) )
                {
                    string target;
                    init( &target );
                    push_n( &target, first( &name ), size( &name ) - 4 );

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

        cleanup( &name );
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

        if ( ! parse_ini_file( first( path ), &target_settings ) )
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

typedef struct
{
    string name;
    string section;
} mode_entry_t;

static int cmp_mode_entry( void const * lhs, void const * rhs )
{
    mode_entry_t * a = (mode_entry_t *)lhs;
    mode_entry_t * b = (mode_entry_t *)rhs;
    return strcmp( first( &a->name ), first( &b->name ) );
}

bool list_links( void )
{
    vec( mode_entry_t ) modes;
    map( string, string ) targets;
    vec( target_entry_t ) entries;
    string inifiles;
    string bin_key;

    init( &modes );

    for_each( &g_ctx.settings, key, val )
    {
        if ( size( key ) > 6 && str_starts_with( key, "modes." ) && size( val ) > 0 )
        {
            mode_entry_t entry;
            init( &entry.name );
            push_fmt( &entry.name, first( key ) + 6 );
            init_clone( &entry.section, val );

            if ( push( &modes, entry ) == NULL )
            {
                cleanup( &entry.name );
                cleanup( &entry.section );
            }
        }
    }

    if ( size( &modes ) == 0 )
    {
        SOLOG( ERR, "No modes configured." );
        cleanup( &modes );
        return false;
    }

    if ( size( &modes ) > 1 )
    {
        qsort( first( &modes ), size( &modes ), sizeof( mode_entry_t ), cmp_mode_entry );
    }

    for_each( &modes, mode )
    {
        printf( "cr%s\n", first( &mode->name ) );
    }

    inifiles = get_setting_expanded( "settings", "inifiles" );
    init( &targets );
    init( &entries );
    init( &bin_key );

    foreach( first( &inifiles ), ";", list_targets_cb, &targets );
    erase( &targets, "crosscc" );
    erase( &targets, "config" );

    for_each( &targets, target, path )
    {
        target_entry_t entry;
        init_clone( &entry.name, target );
        init( &entry.description );
        init_clone( &entry.path, path );

        if ( push( &entries, entry ) == NULL )
        {
            cleanup( &entry.name );
            cleanup( &entry.description );
            cleanup( &entry.path );
        }
    }

    if ( size( &entries ) > 1 )
    {
        qsort( first( &entries ), size( &entries ), sizeof( target_entry_t ), cmp_target_entry );
    }

    for_each( &entries, entry )
    {
        map( string, string ) target_settings;
        init( &target_settings );

        if ( ! parse_ini_file( first( &entry->path ), &target_settings ) )
        {
            SOLOG( WARN, "Skipping malformed target file '%s'", first( &entry->path ) );
            cleanup( &target_settings );
            continue;
        }

        for_each( &modes, mode )
        {
            string * bin;
            clear( &bin_key );
            push_fmt( &bin_key, first( &mode->section ), ".binary" );
            bin = get( &target_settings, first( &bin_key ) );

            if ( bin != NULL && size( bin ) > 0 )
            {
                printf( "%s-cr%s\n", first( &entry->name ), first( &mode->name ) );
            }
        }

        cleanup( &target_settings );
    }

    for_each( &entries, entry )
    {
        cleanup( &entry->name );
        cleanup( &entry->description );
        cleanup( &entry->path );
    }

    for_each( &modes, mode )
    {
        cleanup( &mode->name );
        cleanup( &mode->section );
    }

    cleanup( &bin_key );
    cleanup( &entries );
    cleanup( &targets );
    cleanup( &inifiles );
    cleanup( &modes );
    return true;
}
