// NOT A HEADER FILE!
#ifndef READWAV_H
#define READWAV_H

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

/* WAVE READING CODE ***********************************************/

typedef struct WAVE_FMT {
	unsigned short int format;
	unsigned short int channels;
	unsigned int sample_rate;
	unsigned int bytes_sec;
	unsigned short int frame_size;
	unsigned short int bits_sample;
} WAVE_FMT;


typedef struct WAVE_SRC {
	WAVE_FMT fmt;
	VIRTUAL_FILE *fp;
	size_t chunk_left, chunk_base;
	int cur_chn;
	unsigned char *data, *database;
	int basefp;
	unsigned char *streambuffer;
	int stream;
} WAVE_SRC;

int open_wave_src(WAVE_SRC *wav, const char *filename);
int get_next_wav_sample(WAVE_SRC *wav);
void close_wave_src(WAVE_SRC *wav);

int osl_fgetc(VIRTUAL_FILE *f) {
	unsigned char c = 0;
	if (VirtualFileRead(&c, 1, 1, f) != 1)
		return -1;
	return (int)c;
}

unsigned int fgetu16(VIRTUAL_FILE *fp) {
	int a = osl_fgetc(fp);
	int b = osl_fgetc(fp);
	if (a < 0 || b < 0)
		return 0;
	return (unsigned int)a | ((unsigned int)b << 8);
}

unsigned long fgetu32(VIRTUAL_FILE *fp) {
	int a = osl_fgetc(fp);
	int b = osl_fgetc(fp);
	int c = osl_fgetc(fp);
	int d = osl_fgetc(fp);
	if (a < 0 || b < 0 || c < 0 || d < 0)
		return 0;
	return (unsigned long)(unsigned int)a |
	       ((unsigned long)(unsigned int)b << 8) |
	       ((unsigned long)(unsigned int)c << 16) |
	       ((unsigned long)(unsigned int)d << 24);
}

static int wav_read_u16(VIRTUAL_FILE *fp, unsigned short *out) {
	unsigned char b[2];
	if (VirtualFileRead(b, 2, 1, fp) != 2)
		return 0;
	*out = (unsigned short)((unsigned int)b[0] | ((unsigned int)b[1] << 8));
	return 1;
}

static int wav_read_u32(VIRTUAL_FILE *fp, unsigned int *out) {
	unsigned char b[4];
	if (VirtualFileRead(b, 4, 1, fp) != 4)
		return 0;
	*out = (unsigned int)b[0] |
	       ((unsigned int)b[1] << 8) |
	       ((unsigned int)b[2] << 16) |
	       ((unsigned int)b[3] << 24);
	return 1;
}

static int wav_skip(VIRTUAL_FILE *fp, unsigned int bytes) {
	if (bytes == 0)
		return 1;
	if (bytes > (unsigned int)INT_MAX)
		return 0;
	int before = VirtualFileTell(fp);
	if (before < 0 || bytes > (unsigned int)(INT_MAX - before))
		return 0;
	VirtualFileSeek(fp, (int)bytes, SEEK_CUR);
	return VirtualFileTell(fp) > before;
}

/* get_fmt() ***************************
   Reads a format chunk from a wav file.
   Returns 0 for success or negative for failure.
 */
int get_fmt(WAVE_FMT *format, VIRTUAL_FILE *fp) {
	unsigned int fmt_len;

	if (!wav_read_u32(fp, &fmt_len) || fmt_len < 16)
		return -3;

	if (!wav_read_u16(fp, &format->format) ||
	    !wav_read_u16(fp, &format->channels) ||
	    !wav_read_u32(fp, &format->sample_rate) ||
	    !wav_read_u32(fp, &format->bytes_sec) ||
	    !wav_read_u16(fp, &format->frame_size) ||
	    !wav_read_u16(fp, &format->bits_sample)) {
		return -3;
	}

	if (format->channels < 1 || format->channels > 2 ||
	    format->sample_rate == 0 ||
	    format->bits_sample < 8 || format->bits_sample > 32 ||
	    (format->bits_sample & 7) != 0) {
		return -3;
	}

	if (!wav_skip(fp, fmt_len - 16))
		return -3;
	return 0;
}

void close_wave_src(WAVE_SRC *wav) {
	VirtualFileClose(wav->fp);
	wav->fp = 0;
}

/* open_wave_src() *********************
   Opens a RIFF WAVE (.wav) file for reading through
   get_next_wav_sample().  Returns the following error codes:
     -1  could not open; details are in errno
     -2  bad signature
     -3  bad format metadata or no format metadata before sample data
     -4  no sample data
 */
int open_wave_src(WAVE_SRC *wav, const char *filename) {
	char buf[256];
	int got_fmt = 0;

	/* open the file */
	wav->fp = VirtualFileOpen((void *)filename, 0, VF_AUTO, VF_O_READ);
	if (!wav->fp)
		return -1;

	/* read the header */
	if (VirtualFileRead(buf, 12, 1, wav->fp) < 12) {
		close_wave_src(wav);
		return -2;
	}

	/* check for RIFF/WAVE signature */
	if (memcmp("RIFF", buf, 4) || memcmp("WAVE", buf + 8, 4)) {
		close_wave_src(wav);
		return -2;
	}

	/* parse chunks */
	while (VirtualFileRead(buf, 4, 1, wav->fp) == 4) {
		if (!memcmp("fmt ", buf, 4)) {
			int errc = get_fmt(&(wav->fmt), wav->fp);
			if (errc < 0) {
				close_wave_src(wav);
				return -3;
			}
			got_fmt = 1;
		} else if (!memcmp("data", buf, 4)) {
			unsigned int data_size = 0;
			if (!got_fmt) {
				close_wave_src(wav);
				return -3;
			}

			if (!wav_read_u32(wav->fp, &data_size) || data_size == 0 || data_size > (unsigned int)INT_MAX) {
				close_wave_src(wav);
				return -4;
			}
			wav->chunk_left = data_size;

			/* at this point, we have success */
			wav->cur_chn = 0;
			return 0;
		} else { /* skip unrecognized chunk type */
			unsigned int chunk_size = 0;

			if (!wav_read_u32(wav->fp, &chunk_size) || !wav_skip(wav->fp, chunk_size)) {
				close_wave_src(wav);
				return -4;
			}
		}
	}
	/* we've come to the end of all the chunks and found no data */
	close_wave_src(wav);
	return -4;
}

/* get_next_wav_sample() ***************
   Get the next sample from a wav file.
 */
int get_next_wav_sample(WAVE_SRC *wav) {
	int cur_sample = 0;
	int i;

	if (wav->chunk_left == 0)
		return 0;

	for (i = 0; i < wav->fmt.bits_sample && wav->chunk_left > 0; i += 8) {
		int c;
		if (wav->stream)
			c = *wav->streambuffer++;
		else
			c = *wav->data++;

		cur_sample >>= 8;
		cur_sample |= (c & 0xff) << 8;
		wav->chunk_left--;
	}

	if (wav->fmt.bits_sample <= 8) /* handle unsigned samples */
		cur_sample -= 32768;
	cur_sample = (signed short)cur_sample; /* sign-extend */

	if (++wav->cur_chn >= wav->fmt.channels)
		wav->cur_chn = 0;

	return cur_sample;
}

#endif
