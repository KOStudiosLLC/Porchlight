#ifndef CONF_SD_H
#define CONF_SD_H

#include "configuration.h"

#ifdef __cplusplus
extern "C"
{
#endif

/* iniPath: the settings to go by instead of nds-bootstrap.ini, or NULL */
int loadFromSD(configuration* conf, const char *bootstrapPath, const char *iniPath);

#ifdef __cplusplus
}
#endif

#endif // CONF_SD_H
