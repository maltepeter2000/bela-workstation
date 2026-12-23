// eps_imgwrite — writing into Ensoniq disk images of every format the loader reads, not
// only raw ones (EPSP, Peter 2026-12-23): the file system is changed by eps_fs's Volume on a
// raw image; an image in a container is unpacked into a raw one beside it first and packed
// back afterwards, in its own format:
//   raw (floppy, SCSI / ZuluSCSI)  written in place, old blocks into <image>.undo (as before)
//   EDE / EDA (Giebler)            the skip table made anew: a block that holds only the
//                                  formatting pattern (6D B6) is skipped, the rest kept
//   GKH                            the image's bytes replaced where they are (same size)
//   HFE (HxC / Gotek, MFM)         the data fields of the sectors that changed re-encoded in the
//                                  track bits (their CRC too); everything else stays as it was
// Before a container is first rewritten, the original is copied to <image>.bak (kept).
// Mirage disks are not written.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "eps_fs.h"
#include "eps_loader.h"

namespace eps {

bool imageWritable(const std::string &path);    // a format written here (a raw image or a container)

class ImageEdit {
public:
    ImageEdit() = default;
    ~ImageEdit();                                // not committed: nothing changes
    ImageEdit(const ImageEdit &) = delete;
    ImageEdit &operator=(const ImageEdit &) = delete;

    bool open(const std::string &path, std::string &err);
    Volume &volume() { return vol_; }
    bool commit(std::string &err);               // the changes into the image file

private:
    std::string path_, temp_;
    ImageFormat format_ = ImageFormat::Raw;
    std::vector<uint8_t> original_;              // the container's bytes (not for raw)
    size_t gkhOffset_ = 0;
    Volume vol_;
    bool open_ = false;
};

// (for tests and tools) the container's raw image, and the container with a new raw image
bool unpackImage(const std::vector<uint8_t> &file, ImageFormat f, std::vector<uint8_t> &raw, size_t &gkhOffset,
                 std::string &err);
bool packImage(const std::vector<uint8_t> &file, ImageFormat f, const std::vector<uint8_t> &raw, size_t gkhOffset,
               std::vector<uint8_t> &out, std::string &err);
// HFE: the sectors whose bytes differ from raw re-encoded in place
bool patchHfe(std::vector<uint8_t> &hfe, const std::vector<uint8_t> &raw, std::string &err);

}  // namespace eps
