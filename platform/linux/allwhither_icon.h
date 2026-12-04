#ifndef ALLWHITHER_ICON_H
#define ALLWHITHER_ICON_H

typedef struct {
    const unsigned char *bytes;
    unsigned int size;
} AllwhitherIconImage;

extern const AllwhitherIconImage allwhither_icon_images[];
extern const char allwhither_application_id[];
extern const char allwhither_application_description[];

#endif
