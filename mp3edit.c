#include <stdio.h>
#include <string.h>
#include "mp3_tag_reader.h"

#define HEADER_SIZE 10
#define FRAME_DATA_SIZE 1024

/* Read the tag size stored in the ID3 header. */
static unsigned int getTagSize(unsigned char header[])
{
    return ((unsigned int)(header[6] & 0x7F) << 21) |
           ((unsigned int)(header[7] & 0x7F) << 14) |
           ((unsigned int)(header[8] & 0x7F) << 7)  |
           (unsigned int)(header[9] & 0x7F);
}

/* Read the size stored in a frame header. */
static unsigned int getFrameSize(unsigned char header[])
{
    return ((unsigned int)header[4] << 24) |
           ((unsigned int)header[5] << 16) |
           ((unsigned int)header[6] << 8)  |
           (unsigned int)header[7];
}

/* Return the ID3 frame that belongs to this command-line option. */
static char *getFrameID(char *editOption)
{
    if (strcmp(editOption, "-t") == 0) return "TIT2";
    if (strcmp(editOption, "-a") == 0) return "TPE1";
    if (strcmp(editOption, "-A") == 0) return "TALB";
    if (strcmp(editOption, "-y") == 0) return "TYER";
    if (strcmp(editOption, "-m") == 0) return "TCON";
    if (strcmp(editOption, "-c") == 0) return "COMM";
    return NULL;
}

/* Return the field name to print after editing. */
static char *getFieldName(char *editOption)
{
    if (strcmp(editOption, "-t") == 0) return "Title";
    if (strcmp(editOption, "-a") == 0) return "Artist";
    if (strcmp(editOption, "-A") == 0) return "Album";
    if (strcmp(editOption, "-y") == 0) return "Year";
    if (strcmp(editOption, "-m") == 0) return "Content";
    if (strcmp(editOption, "-c") == 0) return "Comment";
    return "Field";
}

/* Find where the text starts, keeping a comment's language and description. */
static int getTextStart(unsigned char data[], unsigned int size,
                        int isComment, unsigned int *textStart)
{
    unsigned int position;
    unsigned char encoding;

    if (size == 0)
        return 0;

    encoding = data[0];

    if (encoding == 0)
    {
        if (!isComment)
        {
            *textStart = 1;
            return 1;
        }

        /* A comment starts with encoding, language, and a zero-ended description. */
        position = 4;
        while (position < size && data[position] != 0)
            position++;

        if (position == size)
            return 0;

        *textStart = position + 1;
        return 1;
    }

    if (encoding == 1)
    {
        if (!isComment)
        {
            /* Keep the byte order mark before the UTF-16 text. */
            if (size < 3 || !((data[1] == 0xFF && data[2] == 0xFE) ||
                              (data[1] == 0xFE && data[2] == 0xFF)))
                return 0;
            *textStart = 3;
            return 1;
        }

        /* The comment description is UTF-16 and ends with two zero bytes. */
        position = 4;
        if (size < 6 || !((data[position] == 0xFF && data[position + 1] == 0xFE) ||
                          (data[position] == 0xFE && data[position + 1] == 0xFF)))
            return 0;

        position += 2;
        while (position + 1 < size &&
               !(data[position] == 0 && data[position + 1] == 0))
            position += 2;

        if (position + 1 >= size)
            return 0;

        *textStart = position + 2;

        /* Keep the comment text BOM too, when the file has one here. */
        if (*textStart + 1 < size &&
            ((data[*textStart] == 0xFF && data[*textStart + 1] == 0xFE) ||
             (data[*textStart] == 0xFE && data[*textStart + 1] == 0xFF)))
            *textStart += 2;

        return 1;
    }

    return 0;
}

/* Write the replacement text and clear any old text left in the frame. */
static int writeText(FILE *file, long dataPosition,
                     unsigned int frameSize, unsigned int textStart,
                     const char *newValue, int isUtf16, int littleEndian)
{
    size_t length;
    size_t i;
    unsigned int available;
    unsigned int bytesToWrite;
    unsigned int position;

    length = strlen(newValue);
    available = frameSize - textStart;

    if (isUtf16)
    {
        /* This small editor accepts plain English input and stores each letter as UTF-16. */
        for (i = 0; i < length; i++)
        {
            if ((unsigned char)newValue[i] > 0x7F)
                return 0;
        }

        bytesToWrite = (unsigned int)(length * 2);
        if (bytesToWrite > available || (available - bytesToWrite) % 2 != 0)
            return 0;

        if (fseek(file, dataPosition + textStart, SEEK_SET) != 0)
            return 0;

        for (i = 0; i < length; i++)
        {
            unsigned char letter = (unsigned char)newValue[i];
            if (littleEndian)
            {
                if (fputc(letter, file) == EOF || fputc(0, file) == EOF)
                    return 0;
            }
            else
            {
                if (fputc(0, file) == EOF || fputc(letter, file) == EOF)
                    return 0;
            }
        }

        position = bytesToWrite;
        while (position < available)
        {
            if (fputc(0, file) == EOF)
                return 0;
            position++;
        }
        return 1;
    }

    if (length > available || fseek(file, dataPosition + textStart, SEEK_SET) != 0)
        return 0;

    if (fwrite(newValue, 1, length, file) != length)
        return 0;

    for (position = (unsigned int)length; position < available; position++)
    {
        if (fputc(0, file) == EOF)
            return 0;
    }

    return 1;
}

/* Edit one existing ID3v2.3 field without moving the audio data. */
void editMp3File(char *editOption, char *newValue, char *fileName)
{
    FILE *mp3File;
    unsigned char tagHeader[HEADER_SIZE];
    unsigned char frameHeader[HEADER_SIZE];
    unsigned char frameData[FRAME_DATA_SIZE];
    char frameID[5];
    char *wantedFrame;
    unsigned int tagSize;
    unsigned int bytesLeft;
    unsigned int frameSize;
    unsigned int textStart;
    unsigned int i;
    long dataPosition;
    int isComment;
    int isUtf16;
    int littleEndian;

    wantedFrame = getFrameID(editOption);
    if (wantedFrame == NULL)
    {
        printf("Invalid edit option.\n");
        return;
    }

    mp3File = fopen(fileName, "r+b");
    if (mp3File == NULL)
    {
        printf("Could not open the MP3 file for editing.\n");
        return;
    }

    if (fread(tagHeader, 1, HEADER_SIZE, mp3File) != HEADER_SIZE ||
        memcmp(tagHeader, "ID3", 3) != 0)
    {
        printf("No ID3 tag was found.\n");
        fclose(mp3File);
        return;
    }

    if (tagHeader[3] != 3 || tagHeader[4] != 0)
    {
        printf("Only ID3v2.3.0 files are supported.\n");
        fclose(mp3File);
        return;
    }

    if ((tagHeader[5] & 0xC0) != 0)
    {
        printf("This ID3 tag uses an extra format option that is not handled yet.\n");
        fclose(mp3File);
        return;
    }

    for (i = 6; i < 10; i++)
    {
        if ((tagHeader[i] & 0x80) != 0)
        {
            printf("The ID3 tag size is not valid.\n");
            fclose(mp3File);
            return;
        }
    }

    tagSize = getTagSize(tagHeader);
    bytesLeft = tagSize;
    isComment = strcmp(wantedFrame, "COMM") == 0;

    while (bytesLeft >= HEADER_SIZE)
    {
        if (fread(frameHeader, 1, HEADER_SIZE, mp3File) != HEADER_SIZE)
        {
            printf("Could not read a frame header.\n");
            fclose(mp3File);
            return;
        }

        bytesLeft -= HEADER_SIZE;
        if (frameHeader[0] == 0)
            break;

        memcpy(frameID, frameHeader, 4);
        frameID[4] = '\0';
        frameSize = getFrameSize(frameHeader);

        if (frameSize > bytesLeft)
        {
            printf("A frame size is not valid.\n");
            fclose(mp3File);
            return;
        }

        dataPosition = ftell(mp3File);

        if (strcmp(frameID, wantedFrame) == 0)
        {
            if (frameSize > sizeof(frameData) || frameSize == 0 ||
                fread(frameData, 1, frameSize, mp3File) != frameSize)
            {
                printf("This field is too large to edit in this version.\n");
                fclose(mp3File);
                return;
            }

            if (!getTextStart(frameData, frameSize, isComment, &textStart))
            {
                printf("This field's text format or comment description is not supported.\n");
                fclose(mp3File);
                return;
            }

            isUtf16 = frameData[0] == 1;
            littleEndian = isUtf16 &&
                (isComment ? frameData[4] == 0xFF : frameData[1] == 0xFF);

            if (!writeText(mp3File, dataPosition, frameSize,
                           textStart, newValue, isUtf16, littleEndian))
            {
                printf("The new value does not fit, or contains characters this editor cannot write.\n");
                fclose(mp3File);
                return;
            }

            fflush(mp3File);
            printf("%s changed successfully.\n", getFieldName(editOption));
            fclose(mp3File);
            return;
        }

        if (fseek(mp3File, (long)frameSize, SEEK_CUR) != 0)
        {
            printf("Could not move to the next frame.\n");
            fclose(mp3File);
            return;
        }

        bytesLeft -= frameSize;
    }

    fclose(mp3File);
    printf("The field was not found in this MP3 file.\n");
}


