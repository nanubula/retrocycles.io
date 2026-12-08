/* See gDesktopUpdateState.h. */

#include "gDesktopUpdateState.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void gUpdStateInit( gUpdState * state )
{
    memset( state, 0, sizeof( *state ) );
}

static int ParseNumber( char const * s )
{
    long long value = 0;
    int digits = 0;
    while ( *s >= '0' && *s <= '9' && digits < 10 )
    {
        value = value * 10 + ( *s - '0' );
        ++s;
        ++digits;
    }
    if ( digits == 0 || digits > 9 || ( *s != 0 && *s != ' ' && *s != '\r' && *s != '\n' ) )
        return 0;
    return (int)value;
}

int gUpdParseRelease( char const * text )
{
    if ( strncmp( text, "desktop.", 8 ) != 0 || text[8] == '0' )
        return 0;
    return ParseNumber( text + 8 );
}

char const * gUpdReleaseName( int release, char * out, int size )
{
    char rebuild[8] = "";
    if ( release % 100 != 0 )
        snprintf( rebuild, sizeof( rebuild ), ".%d", release % 100 );
    snprintf( out, (size_t)size, "%d.%d.%d%s%s", release / 1000000, release / 10000 % 100, release / 100 % 100, rebuild, release < 1000000 ? " beta" : "" );
    return out;
}

char const * gUpdVersionTag( int release, char * out, int size )
{
    char rebuild[8] = "";
    if ( release % 100 != 0 )
        snprintf( rebuild, sizeof( rebuild ), ".%d", release % 100 );
    snprintf( out, (size_t)size, "io-%d.%d.%d%s", release / 1000000, release / 10000 % 100, release / 100 % 100, rebuild );
    return out;
}

int gUpdParseReleaseFile( char const * text, char * package, int package_size )
{
    char const * end;
    int const n = gUpdParseRelease( text );
    if ( package_size > 0 )
        package[0] = 0;
    if ( n <= 0 )
        return 0;
    end = strchr( text, '\n' );
    if ( end && package_size > 0 )
    {
        int length = 0;
        ++end;
        while ( end[length] && end[length] != '\n' && end[length] != '\r' )
            ++length;
        if ( length < package_size )
        {
            memcpy( package, end, (size_t)length );
            package[length] = 0;
        }
    }
    return n;
}

int gUpdStateIsBad( gUpdState const * state, int release )
{
    int i;
    for ( i = 0; i < state->n_bad; ++i )
        if ( state->bad[i] == release )
            return 1;
    return 0;
}

void gUpdStateAddBad( gUpdState * state, int release )
{
    if ( release <= 0 || gUpdStateIsBad( state, release ) )
        return;
    /* full: the oldest goes, a release older than those is long out of reach */
    if ( state->n_bad == GUPD_MAX_BAD )
    {
        memmove( state->bad, state->bad + 1, sizeof( state->bad[0] ) * ( GUPD_MAX_BAD - 1 ) );
        --state->n_bad;
    }
    state->bad[state->n_bad++] = release;
}

void gUpdStateParse( char const * text, gUpdState * state )
{
    gUpdStateInit( state );
    while ( *text )
    {
        char const * end = strchr( text, '\n' );
        char const * value = strchr( text, ' ' );
        size_t const line = end ? (size_t)( end - text ) : strlen( text );
        if ( value && (size_t)( value - text ) < line )
        {
            size_t const name = (size_t)( value - text );
            ++value;
            if ( name == 7 && !memcmp( text, "pending", 7 ) ) state->pending = ParseNumber( value );
            else if ( name == 6 && !memcmp( text, "trying", 6 ) ) state->trying = ParseNumber( value );
            else if ( name == 11 && !memcmp( text, "trying_from", 11 ) ) state->trying_from = ParseNumber( value );
            else if ( name == 8 && !memcmp( text, "attempts", 8 ) ) state->attempts = ParseNumber( value );
            else if ( name == 8 && !memcmp( text, "previous", 8 ) ) state->previous = ParseNumber( value );
            else if ( name == 7 && !memcmp( text, "highest", 7 ) ) state->highest = ParseNumber( value );
            else if ( name == 11 && !memcmp( text, "rolled_back", 11 ) ) state->rolled_back = ParseNumber( value );
            else if ( name == 3 && !memcmp( text, "bad", 3 ) ) gUpdStateAddBad( state, ParseNumber( value ) );
            else if ( name == 3 && !memcmp( text, "key", 3 ) )
            {
                size_t length = line - name - 1;
                size_t i;
                int good;
                if ( length > 0 && value[length - 1] == '\r' )
                    --length;
                good = length == GUPD_KEY_CHARS;
                for ( i = 0; good && i < length; ++i )
                    good = ( value[i] >= '0' && value[i] <= '9' ) || ( value[i] >= 'a' && value[i] <= 'f' );
                if ( good )
                {
                    memcpy( state->key, value, GUPD_KEY_CHARS );
                    state->key[GUPD_KEY_CHARS] = 0;
                }
            }
        }
        if ( !end )
            break;
        text = end + 1;
    }
}

int gUpdStateFormat( gUpdState const * state, char * out, int size )
{
    int used = 0, i;
    if ( size <= 0 )
        return -1;
    out[0] = 0;
#define GUPD_LINE( name, value ) \
    if ( value ) \
    { \
        int const n = snprintf( out + used, (size_t)( size - used ), "%s %d\n", name, value ); \
        if ( n < 0 || n >= size - used ) return -1; \
        used += n; \
    }
    GUPD_LINE( "pending", state->pending )
    GUPD_LINE( "trying", state->trying )
    GUPD_LINE( "trying_from", state->trying_from )
    GUPD_LINE( "attempts", state->attempts )
    GUPD_LINE( "previous", state->previous )
    GUPD_LINE( "highest", state->highest )
    GUPD_LINE( "rolled_back", state->rolled_back )
    for ( i = 0; i < state->n_bad; ++i )
    {
        GUPD_LINE( "bad", state->bad[i] )
    }
#undef GUPD_LINE
    if ( state->key[0] )
    {
        int const n = snprintf( out + used, (size_t)( size - used ), "key %s\n", state->key );
        if ( n < 0 || n >= size - used )
            return -1;
        used += n;
    }
    return used;
}
