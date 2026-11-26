// The small window of the check at the start (gDesktopUpdateCheckAtStart in gDesktopUpdate.cpp): the release, the size, a bar and PLAY NOW.
// SDL's own debug font, no game data. On its own so that it sees plain SDL3, without the game's SDL compatibility names.

#include "gDesktopUpdateWindow.h"
#include "gDesktopUpdateState.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>

namespace
{
SDL_Window * sg_window = nullptr;
SDL_Renderer * sg_renderer = nullptr;
// in the window's points, at the scale of 2
SDL_FRect const sg_button = { 12, 62, 84, 18 };
}

bool gDesktopUpdateWindowOpen()
{
    // the window opens behind others at times: the first click on PLAY NOW counts all the same
    SDL_SetHint( SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1" );
    if ( !SDL_Init( SDL_INIT_VIDEO ) )
        return false;
    if ( !SDL_CreateWindowAndRenderer( "Retrocycles update", 560, 184, 0, &sg_window, &sg_renderer ) )
        return false;
    SDL_SetRenderScale( sg_renderer, 2, 2 );
    SDL_RaiseWindow( sg_window );
    return true;
}

bool gDesktopUpdateWindowFrame( int release, unsigned long long got, unsigned long long size )
{
    if ( !sg_renderer )
        return false;
    bool playNow = false;
    SDL_Event event;
    while ( SDL_PollEvent( &event ) )
    {
        if ( event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED )
            playNow = true;
        else if ( event.type == SDL_EVENT_KEY_DOWN &&
                  ( event.key.key == SDLK_RETURN || event.key.key == SDLK_KP_ENTER || event.key.key == SDLK_ESCAPE || event.key.key == SDLK_SPACE ) )
            playNow = true;
        else if ( event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT )
        {
            float const x = event.button.x / 2, y = event.button.y / 2;
            if ( x >= sg_button.x && x <= sg_button.x + sg_button.w && y >= sg_button.y && y <= sg_button.y + sg_button.h )
                playNow = true;
        }
    }
    char line[96];
    SDL_SetRenderDrawColor( sg_renderer, 8, 12, 18, 255 );
    SDL_RenderClear( sg_renderer );
    SDL_SetRenderDrawColor( sg_renderer, 230, 237, 243, 255 );
    char name[32];
    snprintf( line, sizeof( line ), "Updating to Retrocycles %s", gUpdReleaseName( release, name, sizeof( name ) ) );
    SDL_RenderDebugText( sg_renderer, 12, 12, line );
    double const mb = 1024.0 * 1024.0;
    if ( size > 0 )
        snprintf( line, sizeof( line ), "%.1f of %.1f MB", double( got ) / mb, double( size ) / mb );
    else
        snprintf( line, sizeof( line ), "%.1f MB", double( got ) / mb );
    SDL_RenderDebugText( sg_renderer, 12, 28, line );
    SDL_FRect const bar = { 12, 44, 256, 8 };
    SDL_RenderRect( sg_renderer, &bar );
    if ( size > 0 )
    {
        float const part = float( std::min( got, size ) ) / float( size );
        SDL_SetRenderDrawColor( sg_renderer, 64, 200, 255, 255 );
        SDL_FRect const done = { bar.x + 1, bar.y + 1, ( bar.w - 2 ) * part, bar.h - 2 };
        SDL_RenderFillRect( sg_renderer, &done );
    }
    SDL_SetRenderDrawColor( sg_renderer, 230, 237, 243, 255 );
    SDL_RenderRect( sg_renderer, &sg_button );
    SDL_RenderDebugText( sg_renderer, sg_button.x + 10, sg_button.y + 5, "PLAY NOW" );
    SDL_SetRenderDrawColor( sg_renderer, 150, 160, 170, 255 );
    SDL_RenderDebugText( sg_renderer, 108, 63, "starts the release" );
    SDL_RenderDebugText( sg_renderer, 108, 73, "you have now" );
    SDL_RenderPresent( sg_renderer );
    return playNow;
}

void gDesktopUpdateWindowClose()
{
    if ( sg_renderer )
        SDL_DestroyRenderer( sg_renderer );
    if ( sg_window )
        SDL_DestroyWindow( sg_window );
    sg_renderer = nullptr;
    sg_window = nullptr;
}
