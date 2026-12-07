#include <stdio.h>
#include <string.h>
#include "mp3_tag_reader.h"

#define HEADER_SIZE 10
#define TEXT_SIZE 256
#define FRAME_DATA_SIZE 1024

/* ID3 stores the tag size using 7 bits from each of these four bytes. */
static unsigned int getTagSize(unsigned char header[])
{
    return ((unsigned int)(header[6] & 0x7F) << 21) |
           ((unsigned int)(header[7] & 0x7F) << 14) |
           ((unsigned int)(header[8] & 0x7F) << 7)  |
           (unsigned int)(header[9] & 0x7F);
}

/* The size inside a v2.3 frame is a normal 4-byte number. */
static unsigned int getFrameSize(unsigned char header[])
{
    return ((unsigned int)header[4] << 24) |
           ((unsigned int)header[5] << 16) |
           ((unsigned int)header[6] << 8)  |
           (unsigned int)header[7];
}

/* Add one character to the output as UTF-8 bytes. */
static int addUtf8Character(char text[], size_t textSize, size_t *textLength,
                            unsigned int character)
{
    unsigned char bytes[4];
    size_t byteCount;

    if (character <= 0x7F)
    {
        bytes[0] = (unsigned char)character;
        byteCount = 1;
    }
    else if (character <= 0x7FF)
    {
        bytes[0] = (unsigned char)(0xC0 | (character >> 6));
        bytes[1] = (unsigned char)(0x80 | (character & 0x3F));
        byteCount = 2;
    }
    else if (character <= 0xFFFF)
    {
        bytes[0] = (unsigned char)(0xE0 | (character >> 12));
        bytes[1] = (unsigned char)(0x80 | ((character >> 6) & 0x3F));
        bytes[2] = (unsigned char)(0x80 | (character & 0x3F));
        byteCount = 3;
    }
    else
    {
        bytes[0] = (unsigned char)(0xF0 | (character >> 18));
        bytes[1] = (unsigned char)(0x80 | ((character >> 12) & 0x3F));
        bytes[2] = (unsigned char)(0x80 | ((character >> 6) & 0x3F));
        bytes[3] = (unsigned char)(0x80 | (character & 0x3F));
        byteCount = 4;
    }

    /* Keep room for the string-ending '\0'. */
    if (*textLength + byteCount >= textSize)
    {
        return 0;
    }

    memcpy(&text[*textLength], bytes, byteCount);
    *textLength += byteCount;
    text[*textLength] = '\0';
    return 1;
}

/* Turn UTF-16 text bytes into the UTF-8 text that printf can display. */
static int decodeUtf16(const unsigned char data[], unsigned int byteCount,
                       int littleEndian, char text[], size_t textSize)
{
    unsigned int i = 0;
    unsigned int first;
    unsigned int second;
    unsigned int character;
    size_t textLength = 0;

    text[0] = '\0';

    if (byteCount % 2 != 0)
    {
        return -1;
    }

    while (i < byteCount)
    {
        if (littleEndian)
        {
            first = (unsigned int)data[i] | ((unsigned int)data[i + 1] << 8);
        }
        else
        {
            first = ((unsigned int)data[i] << 8) | (unsigned int)data[i + 1];
        }
        i += 2;

        /* A zero character ends the text value. */
        if (first == 0)
        {
            break;
        }

        /* Combine a UTF-16 surrogate pair into one full character. */
        if (first >= 0xD800 && first <= 0xDBFF)
        {
            if (i + 1 >= byteCount)
            {
                return -1;
            }

            if (littleEndian)
            {
                second = (unsigned int)data[i] |
                         ((unsigned int)data[i + 1] << 8);
            }
            else
            {
                second = ((unsigned int)data[i] << 8) |
                         (unsigned int)data[i + 1];
            }
            i += 2;

            if (second < 0xDC00 || second > 0xDFFF)
            {
                return -1;
            }

            character = 0x10000 + ((first - 0xD800) << 10) +
                        (second - 0xDC00);
        }
        else if (first >= 0xDC00 && first <= 0xDFFF)
        {
            return -1;
        }
        else
        {
            character = first;
        }

        /* The BOM may also be present at the start of the comment text. */
        if (character == 0xFEFF && textLength == 0)
        {
            continue;
        }

        /* Keep the part that fits if a tag value is longer than our display. */
        if (!addUtf8Character(text, textSize, &textLength, character))
        {
            break;
        }
    }

    return 1;
}

/* Read a normal text frame, such as TIT2 or TPE1. */
static int readTextFrame(FILE *mp3File, unsigned int frameSize,
                         char text[], size_t textSize)
{
    unsigned char textEncoding;
    unsigned char utf16Data[FRAME_DATA_SIZE];
    unsigned int textBytes;
    unsigned int bytesToCopy;
    int littleEndian;

    if (frameSize == 0 || fread(&textEncoding, 1, 1, mp3File) != 1)
    {
        return -1;
    }

    /* Encoding 1 means UTF-16 text that starts with a byte-order mark. */
    if (textEncoding == 1)
    {
        textBytes = frameSize - 1;

        if (textBytes > sizeof(utf16Data))
        {
            strcpy(text, "[text is too long to display]");
            fseek(mp3File, (long)textBytes, SEEK_CUR);
            return 0;
        }

        if (textBytes < 2 ||
            fread(utf16Data, 1, textBytes, mp3File) != textBytes)
        {
            return -1;
        }

        /* FF FE means little-endian; FE FF means big-endian. */
        if (utf16Data[0] == 0xFF && utf16Data[1] == 0xFE)
        {
            littleEndian = 1;
        }
        else if (utf16Data[0] == 0xFE && utf16Data[1] == 0xFF)
        {
            littleEndian = 0;
        }
        else
        {
            return -1;
        }

        return decodeUtf16(&utf16Data[2], textBytes - 2, littleEndian,
                           text, textSize);
    }

    /* Keep showing a clear message for other text formats. */
    if (textEncoding != 0)
    {
        strcpy(text, "[text encoding not handled yet]");
        fseek(mp3File, (long)(frameSize - 1), SEEK_CUR);
        return 0;
    }

    textBytes = frameSize - 1;
    bytesToCopy = textBytes;

    /* Leave one space at the end for the C string's '\0'. */
    if (bytesToCopy >= textSize)
    {
        bytesToCopy = (unsigned int)textSize - 1;
    }

    if (fread(text, 1, bytesToCopy, mp3File) != bytesToCopy)
    {
        return -1;
    }

    text[bytesToCopy] = '\0';

    /* Skip any extra text that did not fit in our display array. */
    if (textBytes > bytesToCopy)
    {
        fseek(mp3File, (long)(textBytes - bytesToCopy), SEEK_CUR);
    }

    return 1;
}

/* A comment frame has a language and a short description before the comment. */
static int readCommentFrame(FILE *mp3File, unsigned int frameSize,
                            char comment[], size_t commentSize)
{
    unsigned char frameData[FRAME_DATA_SIZE];
    unsigned int i;
    unsigned int commentBytes;
    unsigned int character;
    int littleEndian;

    if (frameSize > sizeof(frameData))
    {
        fseek(mp3File, (long)frameSize, SEEK_CUR);
        strcpy(comment, "[comment is too long to display]");
        return 0;
    }

    if (frameSize < 5 || fread(frameData, 1, frameSize, mp3File) != frameSize)
    {
        return -1;
    }

    /* Encoding 1 stores the description and comment as UTF-16. */
    if (frameData[0] == 1)
    {
        if (frameSize < 6)
        {
            return -1;
        }

        /* The description starts after the encoding, language, and BOM. */
        if (frameData[4] == 0xFF && frameData[5] == 0xFE)
        {
            littleEndian = 1;
        }
        else if (frameData[4] == 0xFE && frameData[5] == 0xFF)
        {
            littleEndian = 0;
        }
        else
        {
            return -1;
        }

        i = 6;
        while (i + 1 < frameSize)
        {
            if (littleEndian)
            {
                character = (unsigned int)frameData[i] |
                            ((unsigned int)frameData[i + 1] << 8);
            }
            else
            {
                character = ((unsigned int)frameData[i] << 8) |
                            (unsigned int)frameData[i + 1];
            }

            if (character == 0)
            {
                i += 2;
                return decodeUtf16(&frameData[i], frameSize - i,
                                   littleEndian, comment, commentSize);
            }

            i += 2;
        }

        return -1;
    }

    /* Keep showing a clear message for other text formats. */
    if (frameData[0] != 0)
    {
        strcpy(comment, "[text encoding not handled yet]");
        return 0;
    }

    /* Skip the encoding byte and 3 language bytes, then find description end. */
    i = 4;
    while (i < frameSize && frameData[i] != '\0')
    {
        i++;
    }

    if (i == frameSize)
    {
        return -1;
    }

    i++; /* The comment text starts after the description's '\0'. */
    commentBytes = frameSize - i;

    if (commentBytes >= commentSize)
    {
        commentBytes = (unsigned int)commentSize - 1;
    }

    memcpy(comment, &frameData[i], commentBytes);
    comment[commentBytes] = '\0';
    return 1;
}

/* Open the MP3 and display its ID3v2.3 details. */
void viewMp3File(char *fileName)
{
    FILE *mp3File;
    unsigned char tagHeader[HEADER_SIZE];
    unsigned char frameHeader[HEADER_SIZE];
    char frameID[5];
    char title[TEXT_SIZE] = "";
    char artist[TEXT_SIZE] = "";
    char album[TEXT_SIZE] = "";
    char year[TEXT_SIZE] = "";
    char content[TEXT_SIZE] = "";
    char comment[TEXT_SIZE] = "";
    unsigned int tagSize;
    unsigned int bytesLeft;
    unsigned int frameSize;
    int i;
    int result;

    mp3File = fopen(fileName, "rb");
    if (mp3File == NULL)
    {
        printf("Could not open the MP3 file.\n");
        return;
    }

    /* The ID3 header is the first 10 bytes of an ID3v2 file. */
    if (fread(tagHeader, 1, HEADER_SIZE, mp3File) != HEADER_SIZE)
    {
        printf("The file is too small to have an ID3 tag.\n");
        fclose(mp3File);
        return;
    }

    if (memcmp(tagHeader, "ID3", 3) != 0)
    {
        printf("No ID3 tag was found.\n");
        fclose(mp3File);
        return;
    }

    /* This project is for ID3v2.3.0 only. */
    if (tagHeader[3] != 3 || tagHeader[4] != 0)
    {
        printf("Only ID3v2.3.0 files are supported.\n");
        fclose(mp3File);
        return;
    }

    /* These two tag options need extra handling that is outside this project. */
    if ((tagHeader[5] & 0xC0) != 0)
    {
        printf("This ID3 tag uses an extra format option that is not handled yet.\n");
        fclose(mp3File);
        return;
    }

    /* The top bit of each tag-size byte must be zero. */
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

    /* Read one frame at a time until we reach the end of the tag. */
    while (bytesLeft >= HEADER_SIZE)
    {
        if (fread(frameHeader, 1, HEADER_SIZE, mp3File) != HEADER_SIZE)
        {
            printf("Could not read a frame header.\n");
            fclose(mp3File);
            return;
        }

        bytesLeft -= HEADER_SIZE;

        /* A zero byte means the rest of the tag is empty padding. */
        if (frameHeader[0] == 0)
        {
            break;
        }

        memcpy(frameID, frameHeader, 4);
        frameID[4] = '\0';
        frameSize = getFrameSize(frameHeader);

        if (frameSize > bytesLeft)
        {
            printf("A frame size is not valid.\n");
            fclose(mp3File);
            return;
        }

        if (strcmp(frameID, "TIT2") == 0)
        {
            result = readTextFrame(mp3File, frameSize, title, sizeof(title));
        }
        else if (strcmp(frameID, "TPE1") == 0)
        {
            result = readTextFrame(mp3File, frameSize, artist, sizeof(artist));
        }
        else if (strcmp(frameID, "TALB") == 0)
        {
            result = readTextFrame(mp3File, frameSize, album, sizeof(album));
        }
        else if (strcmp(frameID, "TYER") == 0)
        {
            result = readTextFrame(mp3File, frameSize, year, sizeof(year));
        }
        else if (strcmp(frameID, "TCON") == 0)
        {
            result = readTextFrame(mp3File, frameSize, content, sizeof(content));
        }
        else if (strcmp(frameID, "COMM") == 0)
        {
            result = readCommentFrame(mp3File, frameSize, comment, sizeof(comment));
        }
        else
        {
            /* We do not need other frames for this project, so skip them. */
            if (fseek(mp3File, (long)frameSize, SEEK_CUR) != 0)
            {
                printf("Could not move to the next frame.\n");
                fclose(mp3File);
                return;
            }
            result = 1;
        }

        if (result == -1)
        {
            printf("Could not read the frame data.\n");
            fclose(mp3File);
            return;
        }

        bytesLeft -= frameSize;
    }

    fclose(mp3File);

    printf("\n---------------- SELECTED VIEW DETAILS ----------------\n");
    printf("TITLE   : %s\n", title[0] ? title : "Not found");
    printf("ARTIST  : %s\n", artist[0] ? artist : "Not found");
    printf("ALBUM   : %s\n", album[0] ? album : "Not found");
    printf("YEAR    : %s\n", year[0] ? year : "Not found");
    printf("CONTENT : %s\n", content[0] ? content : "Not found");
    printf("COMMENT : %s\n", comment[0] ? comment : "Not found");
}
