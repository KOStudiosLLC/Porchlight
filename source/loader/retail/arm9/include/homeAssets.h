#ifndef HOME_ASSETS_H
#define HOME_ASSETS_H

#include "home_carousel.h"
#include "home_data.h"

#ifdef SUSPEND_HOME_EXPERIMENT

/* Runs in the frontend before the game starts. The IGM consumes only the
 * completed fixed-size blocks and performs no filesystem work. */
void loadHomeAssets(HomeCarouselAssets *assets, HomeData *data,
                    const char *currentPath);

#ifdef HOME_ASSETS_HOST_TEST
/* Test seam for mapping sd:/ and fat:/ to isolated host directories. */
void loadHomeAssetsFromRoots(HomeCarouselAssets *assets, HomeData *data,
                             const char *currentPath, const char *sdRoot,
                             const char *fatRoot);
#endif

#endif
#endif
