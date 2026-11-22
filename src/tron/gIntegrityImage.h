#ifndef ArmageTron_GINTEGRITYIMAGE_H
#define ArmageTron_GINTEGRITYIMAGE_H

// The image view of client integrity (L3): the one thing of the executable that a challenge can name.
//
// The view is the code and the read-only data of the program, one section after the other, with offsets from 0. Nothing else is in it: no
// heap, no stack, no writable data, no system or other libraries. The release key sits in writable data, so it is outside the view too.
//
// The same view comes from two places, and they must give the same bytes:
//  - the running client: its own loaded sections;
//  - the server and the release tools: the same sections out of the executable file.
//
// Windows: address-space randomisation changes the pointers in these sections. So the view reads every pointer on the executable's relocation
// list as an offset from the image base. Then the base does not change the answer. The check still sees a pointer that a cheat changed.
// Authenticode only adds to the end of the file and to its header, and the view has neither.
// mingw pseudo relocations would change code at start. The Windows build script refuses a build that has any.
//
// wasm: a module cannot read its own code, so the view is the module file as the page fetched it, then
// .rodata of the linear memory. The bounds of .rodata are in the file, in a custom section that the build appends.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

class gIntegrityImageView
{
public:
    //! The running program. False: the system format is not known here. In wasm: the module bytes that the page kept, then .rodata of the live memory.
    bool LoadSelf( std::string & error );
    //! An executable file in memory: "windows-x64" (PE), "linux-x64" (ELF) or "wasm" (a module with the rc_integrity section). Bounds checked: the file may be anything.
    bool LoadExecutable( uint8_t const * file, size_t size, std::string & error );
    //! A file made by ToImageFile. expectedOs: refuse an image of another system; empty takes any.
    bool LoadImageFile( uint8_t const * file, size_t size, std::string const & expectedOs, std::string & error );

    //! It may be called from any thread once the view is loaded.
    bool Read( uint32_t offset, uint8_t * out, uint32_t n ) const;
    uint32_t Size() const { return size_; }
    std::string const & Os() const { return os_; }

    //! The view as one file, what a release records for the servers. Only for a view from a file.
    std::vector< uint8_t > ToImageFile() const;
    //! BLAKE2b-256 of the view's bytes, in hex: the platform's release list names it.
    std::string HashHex() const;

    //! The system of this build, as the protocol names it.
    static char const * ThisOs();

private:
    struct Range
    {
        uint32_t view = 0;              //!< where it starts in the view
        uint32_t size = 0;
        uint8_t const * memory = nullptr;
    };
    bool Finish( std::string & error );
    bool ReadLive( uint32_t offset, uint8_t * out, uint32_t n ) const;

    std::vector< Range > ranges_{};
    std::vector< uint32_t > relocations_{}; //!< sorted view offsets of the eight byte pointers to change
    uint64_t base_ = 0;                     //!< what a pointer on the list loses
    std::vector< uint8_t > bytes_{};        //!< the view, if it comes from a file; then the pointers are changed already
    std::string os_{};
    uint32_t size_ = 0;
    uint32_t module_ = 0;                   //!< wasm in the browser: the module bytes come first, through the page, then the ranges
};

#endif
