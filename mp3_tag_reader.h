#ifndef MP3_TAG_READER_H
#define MP3_TAG_READER_H

/* These functions connect main.c to the view and edit parts. */
void viewMp3File(char *fileName);
void editMp3File(char *editOption, char *newValue, char *fileName);

#endif
