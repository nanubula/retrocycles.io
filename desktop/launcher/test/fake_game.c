/* A stand-in for the game in desktop/launcher/test/launcher_test.sh: app/armagetronad of a test install. It does what app/behave.txt
   says, one command for each line, in its working folder (app/, as the launcher starts it):
       started              writes ../update/started.txt for the release in release.txt, as the game does after 5 s and 30 frames
       clear_rolled_back    removes the rolled_back line from ../update/state.txt, as the game does when the player saw the notice
       note <name>          the line in ../runs.txt gets " <name>=yes" if ../<name> is there, else " <name>=no"
       sleep <ms>
       exit <code>          ends with this code (else 0)
   Each start adds one line to ../runs.txt: "game desktop.N" (and its notes), or "check desktop.N" for --desktop-update-check, which
   ends at once with code 0. FAKE_GAME_RUNS_MS=<ms> in the environment: the game that "update and restart" quits. It stays that long
   instead of what behave.txt says, then adds "ended desktop.N". */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

static void Pause( int ms )
{
#ifdef _WIN32
    Sleep( (DWORD)ms );
#else
    usleep( (useconds_t)ms * 1000 );
#endif
}

static void ReadAll( char const * path, char * out, size_t size )
{
    FILE * f = fopen( path, "rb" );
    size_t n = 0;
    if ( f )
    {
        n = fread( out, 1, size - 1, f );
        fclose( f );
    }
    out[n] = 0;
}

static void WriteAll( char const * path, char const * text )
{
    char temporary[256];
    FILE * f;
    snprintf( temporary, sizeof( temporary ), "%s.fake", path );
    f = fopen( temporary, "wb" );
    if ( !f )
        return;
    fputs( text, f );
    fclose( f );
#ifdef _WIN32
    MoveFileExA( temporary, path, MOVEFILE_REPLACE_EXISTING );
#else
    rename( temporary, path );
#endif
}

int main( int argc, char ** argv )
{
    char release[64], behave[4096], line[512], * at, * end;
    int check = 0, code = 0, i;
    FILE * runs;
    for ( i = 1; i < argc; ++i )
        if ( !strcmp( argv[i], "--desktop-update-check" ) )
            check = 1;
    ReadAll( "release.txt", release, sizeof( release ) );
    end = strchr( release, '\n' );
    if ( end )
        *end = 0;
    ReadAll( "behave.txt", behave, sizeof( behave ) );
    snprintf( line, sizeof( line ), "%s %s", check ? "check" : "game", release );
    if ( !check )
    {
        for ( at = behave; *at; at = end ? end + 1 : at + strlen( at ) )
        {
            end = strchr( at, '\n' );
            if ( !strncmp( at, "note ", 5 ) )
            {
                char name[128], path[160];
                FILE * f;
                size_t const length = end ? (size_t)( end - at - 5 ) : strlen( at + 5 );
                snprintf( name, sizeof( name ), "%.*s", (int)length, at + 5 );
                snprintf( path, sizeof( path ), "../%s", name );
                f = fopen( path, "rb" );
                if ( f )
                    fclose( f );
                snprintf( line + strlen( line ), sizeof( line ) - strlen( line ), " %s=%s", name, f ? "yes" : "no" );
            }
            if ( !end )
                break;
        }
    }
    runs = fopen( "../runs.txt", "ab" );
    if ( runs )
    {
        fprintf( runs, "%s\n", line );
        fclose( runs );
    }
    if ( check )
        return 0;
    if ( getenv( "FAKE_GAME_RUNS_MS" ) )
    {
        Pause( atoi( getenv( "FAKE_GAME_RUNS_MS" ) ) );
        runs = fopen( "../runs.txt", "ab" );
        if ( runs )
        {
            fprintf( runs, "ended %s\n", release );
            fclose( runs );
        }
        return 0;
    }
    for ( at = behave; *at; at = end ? end + 1 : at + strlen( at ) )
    {
        end = strchr( at, '\n' );
        if ( !strncmp( at, "started", 7 ) )
        {
            char text[80];
            snprintf( text, sizeof( text ), "%s\n", release );
            WriteAll( "../update/started.txt", text );
        }
        else if ( !strncmp( at, "clear_rolled_back", 17 ) )
        {
            char state[8192], out[8192], * s, * e;
            size_t used = 0;
            ReadAll( "../update/state.txt", state, sizeof( state ) );
            for ( s = state; *s; s = e ? e + 1 : s + strlen( s ) )
            {
                size_t length;
                e = strchr( s, '\n' );
                length = e ? (size_t)( e - s + 1 ) : strlen( s );
                if ( strncmp( s, "rolled_back ", 12 ) != 0 && used + length < sizeof( out ) )
                {
                    memcpy( out + used, s, length );
                    used += length;
                }
                if ( !e )
                    break;
            }
            out[used] = 0;
            WriteAll( "../update/state.txt", out );
        }
        else if ( !strncmp( at, "sleep ", 6 ) )
            Pause( atoi( at + 6 ) );
        else if ( !strncmp( at, "exit ", 5 ) )
            code = atoi( at + 5 );
        if ( !end )
            break;
    }
    return code;
}
