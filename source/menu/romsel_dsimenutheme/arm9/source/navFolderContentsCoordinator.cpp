#include "navFolderContentsCoordinator.h"

namespace NavFolderContentsCoordinator {
namespace {
bool tracking = false;
int curDevice = -1; uint32_t curId = 0, curGeneration = 0;
bool everPublished = false;
int publishedDevice = -1; uint32_t publishedId = 0, publishedGeneration = 0;
int publishedPictures = 0, publishedGiven = 0;
}

void announce(bool isFolder, int device, uint32_t id, uint32_t generation, const char *path, const char *catDir,
              bool showHidden, bool showDirectories, const std::vector<std::string_view> &extensionList) {
    if (!isFolder) {
        if (tracking) { NavFolderContents::cancel(); tracking = false; everPublished = false; }
        return;
    }
    if (tracking && device == curDevice && id == curId && generation == curGeneration) return; // already this identity - no-op, matches begin()'s own idempotency
    curDevice = device; curId = id; curGeneration = generation; tracking = true; everPublished = false; publishedGiven = 0;
    NavFolderContents::begin(device, id, generation, path, catDir, showHidden, showDirectories, extensionList); // no I/O - see navFolderContents.h
}

void service(bool budgetAvailable, Publisher publish) {
    if (!tracking || !budgetAvailable) return; // no card access at all when the caller's own arbitration says not now
    const NavFolderContents::Sample &sample = NavFolderContents::tick(curDevice, curId, curGeneration);
    if (!sample.ready) {                                       // the first ones are there already: they need not wait for the others
        if (sample.given <= publishedGiven) return;
        publishedGiven = sample.given; if (publish) publish(curDevice, curId, curGeneration, sample); return;
    }
    if (everPublished && publishedDevice == curDevice && publishedId == curId && publishedGeneration == curGeneration && publishedPictures == sample.pictures) return; // handed off already, and no folder in it has got its picture since
    publishedPictures = sample.pictures; publishedDevice = curDevice; publishedId = curId; publishedGeneration = curGeneration; everPublished = true;
    if (publish) publish(curDevice, curId, curGeneration, sample);
}

bool reads() { return tracking && !everPublished; }
bool active() { return tracking; }

} // namespace NavFolderContentsCoordinator
