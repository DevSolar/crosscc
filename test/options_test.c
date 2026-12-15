#define _POSIX_C_SOURCE 200809L

#include "support/greatest.h"
#include "context.h"
#include "options.h"

#include <sys/wait.h>
#include <unistd.h>

TEST test_parse_options( void )
{
    string * p0;
    string * p1;
    string * p2;
    char * argv[] = {
        "crosscc",
        "-Wx,v=2",
        "-Wx,dryrun",
        "-Wx,build=release",
        "-Wx,target=x86_64-linux-gnu",
        "main.c",
        "-o",
        "main"
    };
    int argc = (int)( sizeof( argv ) / sizeof( argv[0] ) );

    ctx_init();
    parse_options( argc, argv );

    p0 = get( &g_ctx.passthrough, 0 );
    p1 = get( &g_ctx.passthrough, 1 );
    p2 = get( &g_ctx.passthrough, 2 );

    ASSERT_STR_EQ( "crosscc", first( &g_ctx.command ) );
    ASSERT_EQ( 0, size( &g_ctx.mode ) );
    ASSERT_EQ( 2L, g_ctx.verbose );
    ASSERT_EQ( true, g_ctx.dryrun );
    ASSERT_STR_EQ( "release", first( &g_ctx.build ) );
    ASSERT_STR_EQ( "x86_64-linux-gnu", first( &g_ctx.target ) );
    ASSERT_EQ( 3, size( &g_ctx.passthrough ) );
    ASSERT( p0 != NULL );
    ASSERT_STR_EQ( "main.c", first( p0 ) );
    ASSERT( p1 != NULL );
    ASSERT_STR_EQ( "-o", first( p1 ) );
    ASSERT( p2 != NULL );
    ASSERT_STR_EQ( "main", first( p2 ) );

    ctx_cleanup();
    PASS();
}

static int run_expect_exit( int argc, char * argv[] )
{
    pid_t pid = fork();

    if ( pid == 0 )
    {
        ctx_init();
        parse_options( argc, argv );
        ctx_cleanup();
        _exit( 0 );
    }

    if ( pid > 0 )
    {
        int status = 0;

        if ( waitpid( pid, &status, 0 ) == pid && WIFEXITED( status ) )
        {
            return WEXITSTATUS( status );
        }
    }

    return -1;
}

TEST test_exe_name( void )
{
    char * argv_posix[] = { "/usr/local/bin/crcc" };
    char * argv_win[] = { "C:\\Program Files\\crosscc\\crcc.EXE" };
    char * argv_mixed[] = { "C:\\tools/bin\\crcc.eXe" };
    char * argv_dotexe[] = { "/bin/.exe" };
    char * argv_trailing[] = { "/usr/bin/" };
    char * argv_empty[] = { "" };
    char * argv_null[] = { NULL };

    ctx_init();
    parse_options( 1, argv_posix );
    ASSERT_STR_EQ( "crcc", first( &g_ctx.command ) );
    ASSERT_STR_EQ( "cc", first( &g_ctx.mode ) );
    ctx_cleanup();

    ctx_init();
    parse_options( 1, argv_win );
    ASSERT_STR_EQ( "crcc", first( &g_ctx.command ) );
    ASSERT_STR_EQ( "cc", first( &g_ctx.mode ) );
    ctx_cleanup();

    ctx_init();
    parse_options( 1, argv_mixed );
    ASSERT_STR_EQ( "crcc", first( &g_ctx.command ) );
    ASSERT_STR_EQ( "cc", first( &g_ctx.mode ) );
    ctx_cleanup();

    ASSERT_EQ( EXIT_FAILURE, run_expect_exit( 1, argv_dotexe ) );

    ctx_init();
    parse_options( 1, argv_trailing );
    ASSERT_EQ( 0, size( &g_ctx.command ) );
    ctx_cleanup();

    ctx_init();
    parse_options( 1, argv_empty );
    ASSERT_EQ( 0, size( &g_ctx.command ) );
    ctx_cleanup();

    ctx_init();
    parse_options( 1, argv_null );
    ASSERT_EQ( 0, size( &g_ctx.command ) );
    ctx_cleanup();

    ctx_init();
    parse_options( 0, NULL );
    ASSERT_EQ( 0, size( &g_ctx.command ) );
    ctx_cleanup();

    PASS();
}

TEST test_target_mode_same( void )
{
    char * argv_long[] = {
        "x86_64-linux-gnu-crgcc",
        "-Wx,target=x86_64-linux-gnu",
        "-Wx,mode=gcc"
    };
    char * argv_short[] = {
        "aarch64-linux-gnu-crclang",
        "-Wx,t=aarch64-linux-gnu",
        "-Wx,m=clang"
    };

    ctx_init();
    parse_options( 3, argv_long );
    ASSERT_STR_EQ( "x86_64-linux-gnu", first( &g_ctx.target ) );
    ASSERT_STR_EQ( "gcc", first( &g_ctx.mode ) );
    ctx_cleanup();

    ctx_init();
    parse_options( 3, argv_short );
    ASSERT_STR_EQ( "aarch64-linux-gnu", first( &g_ctx.target ) );
    ASSERT_STR_EQ( "clang", first( &g_ctx.mode ) );
    ctx_cleanup();

    PASS();
}

TEST test_target_mode_conflict( void )
{
    char * argv_diff_target[] = {
        "x86_64-linux-gnu-crgcc",
        "-Wx,target=aarch64-linux-gnu"
    };
    char * argv_diff_mode[] = {
        "x86_64-linux-gnu-crgcc",
        "-Wx,mode=clang"
    };
    char * argv_repeat_target[] = {
        "crosscc",
        "-Wx,target=x86_64-linux-gnu",
        "-Wx,target=aarch64-linux-gnu"
    };

    ASSERT_EQ( EXIT_FAILURE, run_expect_exit( 2, argv_diff_target ) );
    ASSERT_EQ( EXIT_FAILURE, run_expect_exit( 2, argv_diff_mode ) );
    ASSERT_EQ( EXIT_FAILURE, run_expect_exit( 3, argv_repeat_target ) );

    PASS();
}

TEST test_command_prefix( void )
{
    char * argv_crosscc[] = { "crosscc" };
    char * argv_target_crosscc[] = { "x86_64-linux-gnu-crosscc" };
    char * argv_bad_plain[] = { "gcc" };
    char * argv_bad_target[] = { "x86_64-linux-gnu-gcc" };
    char * argv_bad_short[] = { "c" };
    char * argv_bad_other[] = { "mycc" };

    ctx_init();
    parse_options( 1, argv_crosscc );
    ASSERT_EQ( 0, size( &g_ctx.target ) );
    ASSERT_EQ( 0, size( &g_ctx.mode ) );
    ctx_cleanup();

    ctx_init();
    parse_options( 1, argv_target_crosscc );
    ASSERT_STR_EQ( "x86_64-linux-gnu", first( &g_ctx.target ) );
    ASSERT_EQ( 0, size( &g_ctx.mode ) );
    ctx_cleanup();

    ASSERT_EQ( EXIT_FAILURE, run_expect_exit( 1, argv_bad_plain ) );
    ASSERT_EQ( EXIT_FAILURE, run_expect_exit( 1, argv_bad_target ) );
    ASSERT_EQ( EXIT_FAILURE, run_expect_exit( 1, argv_bad_short ) );
    ASSERT_EQ( EXIT_FAILURE, run_expect_exit( 1, argv_bad_other ) );

    PASS();
}

TEST test_verbose_option( void )
{
    char * argv_default[] = { "crosscc" };
    char * argv_bare[] = { "crosscc", "-Wx,v" };
    char * argv_quiet[] = { "crosscc", "-Wx,v=0" };
    char * argv_warn[] = { "crosscc", "-Wx,v=1" };
    char * argv_info[] = { "crosscc", "-Wx,v=2" };

    ctx_init();
    parse_options( 1, argv_default );
    ASSERT_EQ( 1L, g_ctx.verbose );
    ctx_cleanup();

    ctx_init();
    parse_options( 2, argv_bare );
    ASSERT_EQ( 2L, g_ctx.verbose );
    ctx_cleanup();

    ctx_init();
    parse_options( 2, argv_quiet );
    ASSERT_EQ( 0L, g_ctx.verbose );
    ctx_cleanup();

    ctx_init();
    parse_options( 2, argv_warn );
    ASSERT_EQ( 1L, g_ctx.verbose );
    ctx_cleanup();

    ctx_init();
    parse_options( 2, argv_info );
    ASSERT_EQ( 2L, g_ctx.verbose );
    ctx_cleanup();

    PASS();
}

TEST test_xtract_option( void )
{
    char * argv_short[] = { "crosscc", "-Wx,x" };
    char * argv_long[] = { "crosscc", "-Wx,xtract" };

    ctx_init();
    ASSERT_EQ( false, g_ctx.xtract );
    parse_options( 2, argv_short );
    ASSERT_EQ( true, g_ctx.xtract );
    ctx_cleanup();

    ctx_init();
    parse_options( 2, argv_long );
    ASSERT_EQ( true, g_ctx.xtract );
    ctx_cleanup();

    PASS();
}

SUITE( options_suite )
{
    RUN_TEST( test_parse_options );
    RUN_TEST( test_exe_name );
    RUN_TEST( test_target_mode_same );
    RUN_TEST( test_target_mode_conflict );
    RUN_TEST( test_command_prefix );
    RUN_TEST( test_verbose_option );
    RUN_TEST( test_xtract_option );
}
