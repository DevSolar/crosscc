#define _POSIX_C_SOURCE 200809L
#include "support/greatest.h"
#include "config.h"
#include "context.h"
#include "utils.h"

#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void write_text_file( char const * path, char const * content )
{
    FILE * fh = fopen( path, "w" );
    if ( fh )
    {
        fputs( content, fh );
        fclose( fh );
    }
}

TEST test_load_repo_ini_and_target( void )
{
    string * val;
    string k, v;

    ctx_init();

    push_fmt( &g_ctx.config, "ini/config.ini" );
    load_ini();

    val = get_setting( "modes", "cc" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "compiler-c", first( val ) );

    val = get_setting( "sysroot", "link" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "static", first( val ) );

    val = get_setting( "settings", "inifiles" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "ini;{ENV:XDG_DATA_HOME}/crosscc/ini", first( val ) );

    /* Point settings.inifiles to repo's ini/ directory and load aarch64.ini */
    init( &k );
    init( &v );
    push_fmt( &k, "settings.inifiles" );
    push_fmt( &v, "ini" );
    insert( &g_ctx.settings, k, v );

    push_fmt( &g_ctx.target, "aarch64" );
    load_target_ini();

    val = get_setting( "settings", "name" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "aarch64", first( val ) );

    val = get_setting( "settings", "id" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "aarch64-buildroot-linux-musl", first( val ) );

    val = get_setting( "compiler-c", "binary" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "{settings.id}-gcc;clang;gcc", first( val ) );

    val = get_setting( "debugger", "flags" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "-ex \"target remote :1234\"", first( val ) );

    val = get_setting( "sysroot", "checksum" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "b388c480a48e8e9f9b99e3d14e69219c4d61e5a2424a82faecb88a015b781a60", first( val ) );

    ctx_cleanup();
    PASS();
}

TEST test_ini_syntax_features( void )
{
    char const * tmp_ini = "test_syntax_tmp.ini";
    string * val;

    write_text_file( tmp_ini,
        "# Top-level comment\n"
        "; Another comment\n"
        "\n"
        "global_key = global_val\n"
        "\n"
        "[  sec_one  ] # section comment\n"
        "eq_key = value_one ; inline comment\n"
        "colon_key : value_two # hash comment\n"
        "semi_list = a;b;c ; inline comment\n"
        "comment_only_semi = ; only a comment\n"
        "empty_key =\n"
        "single_quoted = 'hello ; world # 1' ; comment after quote\n"
        "double_quoted = \"foo : bar = 2\" # comment after quote\n"
        "continued = part1 \\\n"
        "    part2\n"
    );

    ctx_init();
    push_fmt( &g_ctx.config, tmp_ini );
    load_ini();

    val = get_setting( NULL, "global_key" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "global_val", first( val ) );

    val = get_setting( "sec_one", "eq_key" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "value_one", first( val ) );

    val = get_setting( "sec_one", "colon_key" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "value_two", first( val ) );

    val = get_setting( "sec_one", "semi_list" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "a;b;c", first( val ) );

    val = get_setting( "sec_one", "comment_only_semi" );
    ASSERT( val != NULL );
    ASSERT_EQ( 0, size( val ) );

    val = get_setting( "sec_one", "empty_key" );
    ASSERT( val != NULL );
    ASSERT_EQ( 0, size( val ) );

    val = get_setting( "sec_one", "single_quoted" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "hello ; world # 1", first( val ) );

    val = get_setting( "sec_one", "double_quoted" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "foo : bar = 2", first( val ) );

    val = get_setting( "sec_one", "continued" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "part1 part2", first( val ) );

    ctx_cleanup();
    remove( tmp_ini );
    PASS();
}

TEST test_load_ini_precedence( void )
{
    char const * xdg_dir = "test_xdg_tmp";
    char const * xdg_sub = "test_xdg_tmp/crosscc";
    char const * xdg_ini = "test_xdg_tmp/crosscc/config.ini";
    char const * cwd_ini = "crosscc.ini";
    char const * cli_ini = "test_cli_tmp.ini";
    char const * old_xdg_env = getenv( "XDG_CONFIG_HOME" );
    string saved_xdg;
    string * val;

    init( &saved_xdg );
    if ( old_xdg_env )
    {
        push_fmt( &saved_xdg, old_xdg_env );
    }

    mkdir( xdg_dir, 0700 );
    mkdir( xdg_sub, 0700 );
    write_text_file( xdg_ini, "[origin]\nsource = xdg\n" );
    setenv( "XDG_CONFIG_HOME", xdg_dir, 1 );

    /* 3) Fallback to local_config_file() via XDG_CONFIG_HOME */
    remove( cwd_ini );
    ctx_init();
    load_ini();
    val = get_setting( "origin", "source" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "xdg", first( val ) );
    ctx_cleanup();

    /* 2) Current directory crosscc.ini overrides local_config_file() */
    write_text_file( cwd_ini, "[origin]\nsource = cwd\n" );
    ctx_init();
    load_ini();
    val = get_setting( "origin", "source" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "cwd", first( val ) );
    ctx_cleanup();

    /* 1) Command-line g_ctx.config overrides both crosscc.ini and local_config_file() */
    write_text_file( cli_ini, "[origin]\nsource = cli\n" );
    ctx_init();
    push_fmt( &g_ctx.config, cli_ini );
    load_ini();
    val = get_setting( "origin", "source" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "cli", first( val ) );
    ctx_cleanup();

    /* Cleanup */
    remove( cli_ini );
    remove( cwd_ini );
    remove( xdg_ini );
    rmdir( xdg_sub );
    rmdir( xdg_dir );

    if ( old_xdg_env )
    {
        setenv( "XDG_CONFIG_HOME", first( &saved_xdg ), 1 );
    }
    else
    {
        unsetenv( "XDG_CONFIG_HOME" );
    }
    cleanup( &saved_xdg );

    PASS();
}

TEST test_load_target_ini_search_paths( void )
{
    char const * dir1 = "test_inidir1_tmp";
    char const * dir2 = "test_inidir2_tmp";
    char const * f1 = "test_inidir1_tmp/shared.ini";
    char const * f2 = "test_inidir2_tmp/shared.ini";
    char const * f3 = "test_inidir2_tmp/second_only.ini";
    string k, v;
    string * val;

    mkdir( dir1, 0700 );
    mkdir( dir2, 0700 );
    write_text_file( f1, "[target]\nfrom = dir1\n" );
    write_text_file( f2, "[target]\nfrom = dir2\n" );
    write_text_file( f3, "[target]\nfrom = dir2_only\n" );

    /* Target present in both dir1 and dir2: dir1 wins */
    ctx_init();
    init( &k );
    init( &v );
    push_fmt( &k, "settings.inifiles" );
    push_fmt( &v, "test_inidir1_tmp;test_inidir2_tmp/" );
    insert( &g_ctx.settings, k, v );
    push_fmt( &g_ctx.target, "shared" );

    load_target_ini();
    val = get_setting( "target", "from" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "dir1", first( val ) );
    ctx_cleanup();

    /* Target present only in second directory (with trailing slash) */
    ctx_init();
    init( &k );
    init( &v );
    push_fmt( &k, "settings.inifiles" );
    push_fmt( &v, "test_inidir1_tmp;test_inidir2_tmp/" );
    insert( &g_ctx.settings, k, v );
    push_fmt( &g_ctx.target, "second_only" );

    load_target_ini();
    val = get_setting( "target", "from" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "dir2_only", first( val ) );
    ctx_cleanup();

    remove( f1 );
    remove( f2 );
    remove( f3 );
    rmdir( dir1 );
    rmdir( dir2 );

    PASS();
}

TEST test_list_targets( void )
{
    char const * dir1 = "test_list1_tmp";
    char const * dir2 = "test_list2_tmp";
    char const * t1 = "test_list1_tmp/alpha.ini";
    char const * t1_dup = "test_list2_tmp/alpha.ini";
    char const * t2 = "test_list2_tmp/beta.ini";
    char const * t3 = "test_list1_tmp/gamma.ini";
    char const * t4 = "test_list2_tmp/delta.ini";
    char const * t_bad = "test_list1_tmp/malformed.ini";
    char const * cfg_ini = "test_list1_tmp/config.ini";
    char const * crosscc_ini = "test_list2_tmp/crosscc.ini";
    char const * dot_ini = "test_list1_tmp/.ini";
    char const * non_ini = "test_list1_tmp/readme.txt";
    char const * sub_dir = "test_list1_tmp/subdir.ini";
    char const * out_file = "test_list_out_tmp.txt";
    string k, v;
    int saved_stdout;
    FILE * cap_fh;
    char buf[ 1024 ];
    size_t nread;

    mkdir( dir1, 0700 );
    mkdir( dir2, 0700 );
    mkdir( sub_dir, 0700 );
    write_text_file( t1, "[settings]\nname = alpha\ndescription = First alpha\n" );
    write_text_file( t1_dup, "[settings]\nname = alpha\ndescription = Second alpha\n" );
    write_text_file( t2, "[settings]\nname = beta-long\ndescription = Beta target\n" );
    write_text_file( t3, "[settings]\ndescription = Gamma fallback\n" );
    write_text_file( t4, "[settings]\nname = delta\n" );
    write_text_file( t_bad, "[unclosed\n" );
    write_text_file( cfg_ini, "[settings]\n" );
    write_text_file( crosscc_ini, "[settings]\n" );
    write_text_file( dot_ini, "[settings]\n" );
    write_text_file( non_ini, "ignore me\n" );

    ctx_init();
    init( &k );
    init( &v );
    push_fmt( &k, "settings.inifiles" );
    push_fmt( &v, "test_list1_tmp;test_list2_tmp/" );
    insert( &g_ctx.settings, k, v );

    /* Redirect stdout to capture list_targets() output */
    fflush( stdout );
    saved_stdout = dup( STDOUT_FILENO );
    ASSERT( saved_stdout >= 0 );
    cap_fh = fopen( out_file, "w" );
    ASSERT( cap_fh != NULL );
    dup2( fileno( cap_fh ), STDOUT_FILENO );
    fclose( cap_fh );

    list_targets();

    fflush( stdout );
    dup2( saved_stdout, STDOUT_FILENO );
    close( saved_stdout );

    cap_fh = fopen( out_file, "r" );
    ASSERT( cap_fh != NULL );
    nread = fread( buf, 1, sizeof( buf ) - 1, cap_fh );
    buf[ nread ] = '\0';
    fclose( cap_fh );

    /* Sorted by name, column-aligned to longest name ("beta-long", width 9),
     * empty description omitted without trailing spaces, malformed skipped,
     * and g_ctx.settings not polluted by target .ini keys.
     */
    ASSERT_STR_EQ(
        "alpha      First alpha\n"
        "beta-long  Beta target\n"
        "delta\n"
        "gamma      Gamma fallback\n",
        buf );
    ASSERT( get_setting( "settings", "description" ) == NULL );

    /* Verbose mode: includes resolved path to first matching .ini file */
    g_ctx.verbose = 2;
    fflush( stdout );
    saved_stdout = dup( STDOUT_FILENO );
    ASSERT( saved_stdout >= 0 );
    cap_fh = fopen( out_file, "w" );
    ASSERT( cap_fh != NULL );
    dup2( fileno( cap_fh ), STDOUT_FILENO );
    fclose( cap_fh );

    list_targets();

    fflush( stdout );
    dup2( saved_stdout, STDOUT_FILENO );
    close( saved_stdout );

    cap_fh = fopen( out_file, "r" );
    ASSERT( cap_fh != NULL );
    nread = fread( buf, 1, sizeof( buf ) - 1, cap_fh );
    buf[ nread ] = '\0';
    fclose( cap_fh );

    ASSERT_STR_EQ(
        "alpha      First alpha (test_list1_tmp/alpha.ini)\n"
        "beta-long  Beta target (test_list2_tmp/beta.ini)\n"
        "delta (test_list2_tmp/delta.ini)\n"
        "gamma      Gamma fallback (test_list1_tmp/gamma.ini)\n",
        buf );

    ctx_cleanup();

    remove( out_file );
    remove( t1 );
    remove( t1_dup );
    remove( t2 );
    remove( t3 );
    remove( t4 );
    remove( t_bad );
    remove( cfg_ini );
    remove( crosscc_ini );
    remove( dot_ini );
    remove( non_ini );
    rmdir( sub_dir );
    rmdir( dir1 );
    rmdir( dir2 );

    PASS();
}

TEST test_list_repo_targets( void )
{
    char const * out_file = "test_list_repo_out_tmp.txt";
    string k, v;
    int saved_stdout;
    FILE * cap_fh;
    char buf[ 4096 ];
    size_t nread;

    SKIPm( "repo .ini files under development" );

    ctx_init();
    init( &k );
    init( &v );
    push_fmt( &k, "settings.inifiles" );
    push_fmt( &v, "ini" );
    insert( &g_ctx.settings, k, v );

    fflush( stdout );
    saved_stdout = dup( STDOUT_FILENO );
    ASSERT( saved_stdout >= 0 );
    cap_fh = fopen( out_file, "w" );
    ASSERT( cap_fh != NULL );
    dup2( fileno( cap_fh ), STDOUT_FILENO );
    fclose( cap_fh );

    list_targets();

    fflush( stdout );
    dup2( saved_stdout, STDOUT_FILENO );
    close( saved_stdout );

    cap_fh = fopen( out_file, "r" );
    if ( cap_fh == NULL )
    {
        remove( out_file );
        ctx_cleanup();
        FAIL();
    }
    nread = fread( buf, 1, sizeof( buf ) - 1, cap_fh );
    buf[ nread ] = '\0';
    fclose( cap_fh );
    remove( out_file );
    ctx_cleanup();

    ASSERT_STR_EQ(
        "aarch64             Linux ARM 64-bit LE (musl)\n"
        "aarch64-clang-gnu   Linux ARM 64-bit LE (clang, gcc sysroot)\n"
        "aarch64-clang-musl  Linux ARM 64-bit LE (clang, musl sysroot)\n"
        "aarch64-gcc-gnu     Linux ARM 64-bit LE (gcc, gcc sysroot)\n"
        "aarch64-gcc-musl    Linux ARM 64-bit LE (gcc, musl sysroot)\n"
        "armhf-clang-gnu     Linux ARM 32-bit HF (clang, gcc sysroot)\n"
        "armhf-clang-musl    Linux ARM 32-bit HF (clang, musl sysroot)\n"
        "armhf-gcc-gnu       Linux ARM 32-bit HF (gcc, gcc sysroot)\n"
        "armhf-gcc-musl      Linux ARM 32-bit HF (gcc, musl sysroot)\n"
        "host                Host native toolchain (no sysroot)\n"
        "i686-clang-gnu      Linux x86 32-bit (clang, gcc sysroot)\n"
        "i686-clang-musl     Linux x86 32-bit (clang, musl sysroot)\n"
        "i686-gcc-gnu        Linux x86 32-bit (gcc, gcc sysroot)\n"
        "i686-gcc-musl       Linux x86 32-bit (gcc, musl sysroot)\n"
        "m68k                Linux m68k 32-bit (musl)\n"
        "m68k-clang-gnu      Linux m68k 32-bit (clang, gcc sysroot)\n"
        "m68k-clang-musl     Linux m68k 32-bit (clang, musl sysroot)\n"
        "m68k-gcc-gnu        Linux m68k 32-bit (gcc, gcc sysroot)\n"
        "m68k-gcc-musl       Linux m68k 32-bit (gcc, musl sysroot)\n"
        "ppc64le-clang-gnu   Linux PPC 64-bit LE (clang, gcc sysroot)\n"
        "ppc64le-clang-musl  Linux PPC 64-bit LE (clang, musl sysroot)\n"
        "ppc64le-gcc-gnu     Linux PPC 64-bit LE (gcc, gcc sysroot)\n"
        "ppc64le-gcc-musl    Linux PPC 64-bit LE (gcc, musl sysroot)\n"
        "riscv64-clang-gnu   Linux RISC-V 64-bit (clang, gcc sysroot)\n"
        "riscv64-clang-musl  Linux RISC-V 64-bit (clang, musl sysroot)\n"
        "riscv64-gcc-gnu     Linux RISC-V 64-bit (gcc, gcc sysroot)\n"
        "riscv64-gcc-musl    Linux RISC-V 64-bit (gcc, musl sysroot)\n"
        "s390x-clang-gnu     Linux s390x 64-bit (clang, gcc sysroot)\n"
        "s390x-clang-musl    Linux s390x 64-bit (clang, musl sysroot)\n"
        "s390x-gcc-gnu       Linux s390x 64-bit (gcc, gcc sysroot)\n"
        "s390x-gcc-musl      Linux s390x 64-bit (gcc, musl sysroot)\n"
        "x86_64              Linux x86 64-bit (musl)\n"
        "x86_64-clang-gnu    Linux x86 64-bit (clang, gcc sysroot)\n"
        "x86_64-clang-musl   Linux x86 64-bit (clang, musl sysroot)\n"
        "x86_64-gcc-gnu      Linux x86 64-bit (gcc, gcc sysroot)\n"
        "x86_64-gcc-musl     Linux x86 64-bit (gcc, musl sysroot)\n",
        buf );

    PASS();
}

static int run_resolve_mode_expect_exit( char const * mode )
{
    pid_t pid = fork();

    if ( pid == 0 )
    {
        ctx_init();
        push_fmt( &g_ctx.config, "ini/config.ini" );
        load_ini();

        if ( mode )
        {
            push_fmt( &g_ctx.mode, mode );
        }

        resolve_mode();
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

TEST test_resolve_mode( void )
{
    ctx_init();
    push_fmt( &g_ctx.config, "ini/config.ini" );
    load_ini();

    push_fmt( &g_ctx.mode, "cc" );
    resolve_mode();
    ASSERT_STR_EQ( "compiler-c", first( &g_ctx.mode ) );

    clear( &g_ctx.mode );
    push_fmt( &g_ctx.mode, "ld" );
    resolve_mode();
    ASSERT_STR_EQ( "linker", first( &g_ctx.mode ) );

    ctx_cleanup();

    ASSERT_EQ( EXIT_FAILURE, run_resolve_mode_expect_exit( "bogus" ) );
    ASSERT_EQ( EXIT_FAILURE, run_resolve_mode_expect_exit( NULL ) );

    PASS();
}

static int run_load_target_expect_exit( char const * inifiles, char const * target )
{
    pid_t pid = fork();

    if ( pid == 0 )
    {
        string k, v;

        ctx_init();
        init( &k );
        init( &v );
        push_fmt( &k, "settings.inifiles" );
        push_fmt( &v, inifiles );
        insert( &g_ctx.settings, k, v );
        push_fmt( &g_ctx.target, target );

        load_target_ini();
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

TEST test_settings_include( void )
{
    char const * dir1 = "test_inc1_tmp";
    char const * dir2 = "test_inc2_tmp";
    char const * inc1 = "test_inc1_tmp/inc";
    char const * inc2 = "test_inc2_tmp/inc";
    char const * f_target = "test_inc1_tmp/myarch.ini";
    char const * f_base1 = "test_inc1_tmp/inc/base.ini";
    char const * f_base2 = "test_inc2_tmp/inc/base.ini";
    char const * f_extra = "test_inc2_tmp/inc/extra.ini";
    char const * f_missing_tgt = "test_inc1_tmp/missing_inc.ini";
    char const * f_cycle_tgt = "test_inc1_tmp/cycle_tgt.ini";
    char const * f_cycle_inc = "test_inc1_tmp/inc/cycle.ini";
    string k, v;
    string * val;

    mkdir( dir1, 0700 );
    mkdir( dir2, 0700 );
    mkdir( inc1, 0700 );
    mkdir( inc2, 0700 );

    write_text_file( f_base1,
        "[compiler]\n"
        "flags = -Wall -Wextra\n"
        "release = -O2\n"
        "[linker]\n"
        "binary = base-ld\n"
    );
    write_text_file( f_base2,
        "[compiler]\n"
        "flags = -should-not-win\n"
    );
    write_text_file( f_extra,
        "[archiver]\n"
        "binary = extra-ar\n"
        "[compiler]\n"
        "release = -O3\n"
    );
    write_text_file( f_target,
        "[settings]\n"
        "name = myarch\n"
        "include = base; extra\n"
        "[compiler]\n"
        "flags = -Wall -Wextra --target=myarch\n"
    );
    write_text_file( f_missing_tgt,
        "[settings]\n"
        "include = nonexistent\n"
    );
    write_text_file( f_cycle_tgt,
        "[settings]\n"
        "include = cycle\n"
    );
    write_text_file( f_cycle_inc,
        "[settings]\n"
        "include = cycle\n"
    );

    ctx_init();
    init( &k );
    init( &v );
    push_fmt( &k, "settings.inifiles" );
    push_fmt( &v, "test_inc1_tmp;test_inc2_tmp/" );
    insert( &g_ctx.settings, k, v );
    push_fmt( &g_ctx.target, "myarch" );

    load_target_ini();

    /* Overridden in target after [settings].include */
    val = get_setting( "compiler", "flags" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "-Wall -Wextra --target=myarch", first( val ) );

    /* Second include overrides first include */
    val = get_setting( "compiler", "release" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "-O3", first( val ) );

    /* Inherited from first include (dir1 wins over dir2) */
    val = get_setting( "linker", "binary" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "base-ld", first( val ) );

    /* Inherited from second include in dir2 */
    val = get_setting( "archiver", "binary" );
    ASSERT( val != NULL );
    ASSERT_STR_EQ( "extra-ar", first( val ) );

    ctx_cleanup();

    ASSERT_EQ( EXIT_FAILURE, run_load_target_expect_exit( "test_inc1_tmp;test_inc2_tmp", "missing_inc" ) );
    ASSERT_EQ( EXIT_FAILURE, run_load_target_expect_exit( "test_inc1_tmp", "cycle_tgt" ) );

    remove( f_cycle_inc );
    remove( f_cycle_tgt );
    remove( f_missing_tgt );
    remove( f_target );
    remove( f_extra );
    remove( f_base2 );
    remove( f_base1 );
    rmdir( inc2 );
    rmdir( inc1 );
    rmdir( dir2 );
    rmdir( dir1 );

    PASS();
}

static int run_list_links_expect_exit( void )
{
    pid_t pid = fork();

    if ( pid == 0 )
    {
        ctx_init();
        list_links();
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

TEST test_list_links( void )
{
    char const * dir1 = "test_links1_tmp";
    char const * dir2 = "test_links2_tmp";
    char const * inc1 = "test_links1_tmp/inc";
    char const * f_inc = "test_links1_tmp/inc/base.ini";
    char const * f_alpha = "test_links1_tmp/alpha.ini";
    char const * f_alpha_dup = "test_links2_tmp/alpha.ini";
    char const * f_beta = "test_links2_tmp/beta.ini";
    char const * f_bad = "test_links1_tmp/broken.ini";
    char const * f_cfg = "test_links1_tmp/config.ini";
    char const * f_xcc = "test_links1_tmp/crosscc.ini";
    char const * out_file = "test_links_out_tmp.txt";
    string k, v;
    int saved_stdout;
    FILE * cap_fh;
    char buf[ 1024 ];
    size_t nread;

    ASSERT_EQ( 0, mkdir( dir1, 0700 ) );
    ASSERT_EQ( 0, mkdir( inc1, 0700 ) );
    ASSERT_EQ( 0, mkdir( dir2, 0700 ) );

    write_text_file( f_inc,
        "[linker]\n"
        "binary = base-ld\n"
    );
    write_text_file( f_alpha,
        "[settings]\n"
        "include = base\n"
        "[compiler-c]\n"
        "binary = alpha-cc\n"
        "[debugger]\n"
        "binary =\n"
    );
    write_text_file( f_alpha_dup,
        "[debugger]\n"
        "binary = shadowed-gdb\n"
    );
    write_text_file( f_beta,
        "[compiler-c]\n"
        "binary = beta-cc\n"
        "[debugger]\n"
        "binary = beta-gdb\n"
    );
    write_text_file( f_bad,
        "[unclosed\n"
        "binary = nope\n"
    );
    write_text_file( f_cfg,
        "[compiler-c]\n"
        "binary = ignored\n"
    );
    write_text_file( f_xcc,
        "[compiler-c]\n"
        "binary = ignored\n"
    );

    ctx_init();

    init( &k );
    init( &v );
    push_fmt( &k, "settings.inifiles" );
    push_fmt( &v, "test_links1_tmp;test_links2_tmp" );
    insert( &g_ctx.settings, k, v );

    init( &k );
    init( &v );
    push_fmt( &k, "modes.cc" );
    push_fmt( &v, "compiler-c" );
    insert( &g_ctx.settings, k, v );

    init( &k );
    init( &v );
    push_fmt( &k, "modes.ld" );
    push_fmt( &v, "linker" );
    insert( &g_ctx.settings, k, v );

    init( &k );
    init( &v );
    push_fmt( &k, "modes.db" );
    push_fmt( &v, "debugger" );
    insert( &g_ctx.settings, k, v );

    init( &k );
    init( &v );
    push_fmt( &k, "modes.empty" );
    insert( &g_ctx.settings, k, v );

    fflush( stdout );
    saved_stdout = dup( STDOUT_FILENO );
    ASSERT( saved_stdout >= 0 );
    cap_fh = fopen( out_file, "w" );
    ASSERT( cap_fh != NULL );
    dup2( fileno( cap_fh ), STDOUT_FILENO );
    fclose( cap_fh );

    list_links();

    fflush( stdout );
    dup2( saved_stdout, STDOUT_FILENO );
    close( saved_stdout );

    cap_fh = fopen( out_file, "r" );
    ASSERT( cap_fh != NULL );
    nread = fread( buf, 1, sizeof( buf ) - 1, cap_fh );
    buf[ nread ] = '\0';
    fclose( cap_fh );

    ASSERT_STR_EQ(
        "crcc\n"
        "crdb\n"
        "crld\n"
        "alpha-crcc\n"
        "alpha-crld\n"
        "beta-crcc\n"
        "beta-crdb\n",
        buf );

    ctx_cleanup();

    /* No configured modes -> exits with EXIT_FAILURE */
    ASSERT_EQ( EXIT_FAILURE, run_list_links_expect_exit() );

    remove( out_file );
    remove( f_xcc );
    remove( f_cfg );
    remove( f_bad );
    remove( f_beta );
    remove( f_alpha_dup );
    remove( f_alpha );
    remove( f_inc );
    rmdir( inc1 );
    rmdir( dir2 );
    rmdir( dir1 );

    PASS();
}

SUITE( config_suite )
{
    RUN_TEST( test_load_repo_ini_and_target );
    RUN_TEST( test_ini_syntax_features );
    RUN_TEST( test_load_ini_precedence );
    RUN_TEST( test_load_target_ini_search_paths );
    RUN_TEST( test_list_targets );
    RUN_TEST( test_list_repo_targets );
    RUN_TEST( test_resolve_mode );
    RUN_TEST( test_settings_include );
    RUN_TEST( test_list_links );
}
