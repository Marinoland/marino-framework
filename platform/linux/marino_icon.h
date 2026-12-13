#ifndef MARINO_ICON_H
#define MARINO_ICON_H

typedef struct {
    const unsigned char *bytes;
    unsigned int size;
} MarinoIconImage;

extern const MarinoIconImage marino_icon_images[];
extern const char marino_application_id[];
extern const char marino_application_description[];

#endif
