/*
SPDX-License-Identifier: GPL-2.0-or-later

This file is part of the browser and platform additions to Armagetron Advanced.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

// The state of a game display list when it is called (rGLES2.cpp, the COMPETITIVE tier): what the list set is the
// list's, also a value that was the same at glNewList; the rest is the caller's. Compiling and calling a list need a
// GL context.

#include "doctest.h"
#include "rGLES2.h"

#include <cstdint>

TEST_SUITE("rGLES2 display lists")
{
    // the words: 0 a texture, 1 the capability bits (bit 1: texturing, bit 2: blending)
    TEST_CASE("a texture the list bound stays the list's, also when it was bound at glNewList")
    {
        uint32_t const base[2] = { 7, 1 | 2 };
        uint32_t const list[2] = { 7, 1 | 2 };
        uint32_t const touched[2] = { 0xFFFFFFFFu, 1 };
        uint32_t caller[2] = { 0, 2 };
        sr_GLES2MergeListWords( caller, base, list, touched, 2 );
        CHECK( caller[0] == 7 );
        // texturing as the list enabled it, blending as the caller has it
        CHECK( caller[1] == ( 1 | 2 ) );
    }

    TEST_CASE("what the list did not set is the caller's (a cycle's texture)")
    {
        uint32_t const base[2] = { 7, 1 };
        uint32_t const list[2] = { 7, 1 };
        uint32_t const touched[2] = { 0, 0 };
        uint32_t caller[2] = { 9, 1 | 2 };
        sr_GLES2MergeListWords( caller, base, list, touched, 2 );
        CHECK( caller[0] == 9 );
        CHECK( caller[1] == ( 1 | 2 ) );
    }

    TEST_CASE("a word the list changed is the list's")
    {
        uint32_t const base[2] = { 7, 1 };
        uint32_t const list[2] = { 8, 1 | 2 };
        uint32_t const touched[2] = { 0, 0 };
        uint32_t caller[2] = { 9, 0 };
        sr_GLES2MergeListWords( caller, base, list, touched, 2 );
        CHECK( caller[0] == 8 );
        CHECK( caller[1] == ( 1 | 2 ) );
    }

    TEST_CASE("a capability the list disabled stays off")
    {
        uint32_t const base[1] = { 2 };
        uint32_t const list[1] = { 2 };
        uint32_t const touched[1] = { 1 };
        uint32_t caller[1] = { 1 | 2 };
        sr_GLES2MergeListWords( caller, base, list, touched, 1 );
        CHECK( caller[0] == 2 );
    }

    // a list's vertices before its first color take the caller's color: they go in a batch of their own
    TEST_CASE("the list's first color ends the open batch")
    {
        CHECK( sr_GLES2ColorEndsListBatch( true, false, true ) );
        // no vertices yet, a color of the list's own before, no list
        CHECK_FALSE( sr_GLES2ColorEndsListBatch( true, false, false ) );
        CHECK_FALSE( sr_GLES2ColorEndsListBatch( true, true, true ) );
        CHECK_FALSE( sr_GLES2ColorEndsListBatch( false, false, true ) );
    }

    // the stadium's lists, compiled in the floor mirror's pass (GL_CW): the cycles drawn after a call keep GL_CCW
    TEST_CASE("a layer list leaves the caller's winding when it did not set one")
    {
        CHECK( sr_GLES2ListWinding( GL_CW, GL_CCW, false ) == GL_CCW );
        CHECK( sr_GLES2ListWinding( GL_CW, GL_CCW, true ) == GL_CW );
        CHECK( sr_GLES2ListWinding( GL_FRONT, GL_BACK, false ) == GL_BACK );
    }
}
