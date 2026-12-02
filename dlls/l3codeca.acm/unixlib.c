/* Native MPEG audio decoding for the Wine ACM driver.
 *
 * Copyright 2026 Umeshu Contributors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA
 */

#if 0
#pragma makedep unix
#endif

#include "config.h"

#ifdef HAVE_FFMPEG

#include <stdlib.h>
#include <string.h>
#include <libavcodec/avcodec.h>

#include "ntstatus.h"
#define WIN32_NO_STATUS
#include "unixlib.h"

struct decoder
{
    const AVCodec *codec;
    AVCodecContext *context;
    AVCodecParserContext *parser;
    AVPacket *input;
    AVFrame *frame;
    unsigned int channels, rate, output_pos, output_size;
    int input_pos;
    BOOL end, started;
};

static void destroy_decoder(struct decoder *d)
{
    avcodec_free_context(&d->context);
    av_parser_close(d->parser);
    av_packet_free(&d->input);
    av_frame_free(&d->frame);
    free(d);
}

static NTSTATUS reset_decoder(struct decoder *d)
{
    AVCodecParserContext *parser;
    AVCodecContext *context;

    if (!(parser = av_parser_init(d->codec->id))) return STATUS_NOT_SUPPORTED;
    if (!(context = avcodec_alloc_context3(d->codec)))
    {
        av_parser_close(parser);
        return STATUS_NO_MEMORY;
    }
    context->request_sample_fmt = AV_SAMPLE_FMT_S16;
    context->thread_count = 1;
    if (avcodec_open2(context, d->codec, NULL) < 0)
    {
        avcodec_free_context(&context);
        av_parser_close(parser);
        return STATUS_NOT_SUPPORTED;
    }
    avcodec_free_context(&d->context);
    av_parser_close(d->parser);
    d->context = context;
    d->parser = parser;
    av_packet_unref(d->input);
    av_frame_unref(d->frame);
    d->input_pos = d->output_pos = d->output_size = 0;
    d->end = FALSE;
    return STATUS_SUCCESS;
}

static NTSTATUS decoder_open(void *args)
{
    static const char *const names[] = {"mp1", "mp2", "mp3"};
    struct decoder_open_params *p = args;
    struct decoder *d;
    NTSTATUS status;

    if (!p->layer || p->layer > ARRAY_SIZE(names)) return STATUS_NOT_SUPPORTED;
    if (!(d = calloc(1, sizeof(*d)))) return STATUS_NO_MEMORY;
    d->rate = p->rate;
    d->channels = p->channels;
    /* These are FFmpeg's integer decoders, which support packed S16 output. */
    if (!(d->codec = avcodec_find_decoder_by_name(names[p->layer - 1]))) status = STATUS_NOT_SUPPORTED;
    else if (!(d->input = av_packet_alloc()) || !(d->frame = av_frame_alloc())) status = STATUS_NO_MEMORY;
    else status = reset_decoder(d);
    if (status) destroy_decoder(d);
    else p->handle = (UINT_PTR)d;
    return status;
}

static NTSTATUS decoder_close(void *args)
{
    destroy_decoder((struct decoder *)(UINT_PTR)*(UINT64 *)args);
    return STATUS_SUCCESS;
}

/* winmm submits each WAVEHDR just once, even if the destination fills up.
 * Own unread compressed bytes and keep the cursor in the last decoded frame. */
static NTSTATUS feed(struct decoder *d, const BYTE *src, unsigned int size)
{
    AVPacket *input = d->input;
    int remaining = input->size - d->input_pos;

    if (size > INT_MAX - AV_INPUT_BUFFER_PADDING_SIZE - remaining) return STATUS_NO_MEMORY;
    if (d->input_pos)
    {
        memmove(input->data, input->data + d->input_pos, remaining);
        av_shrink_packet(input, remaining);
        d->input_pos = 0;
    }
    if (av_grow_packet(input, size) < 0) return STATUS_NO_MEMORY;
    memcpy(input->data + remaining, src, size);
    return STATUS_SUCCESS;
}

static NTSTATUS decode_packet(struct decoder *d, AVPacket *packet)
{
    int ret;

    /* The elementary-stream parser can return initial ID3v2 metadata with
     * the first audio frame. Skip the tag including its optional footer. */
    if (packet->size >= 10 && !memcmp(packet->data, "ID3", 3))
    {
        const BYTE *tag = packet->data;
        int length = 10 + ((tag[6] & 127) << 21) + ((tag[7] & 127) << 14) +
                     ((tag[8] & 127) << 7) + (tag[9] & 127);
        if (tag[3] == 4 && (tag[5] & 0x10)) length += 10;
        if (length >= packet->size) return STATUS_SUCCESS;
        packet->data += length;
        packet->size -= length;
    }
    ret = avcodec_send_packet(d->context, packet);
    if (ret == AVERROR_INVALIDDATA) return STATUS_SUCCESS;
    if (ret < 0) return STATUS_UNSUCCESSFUL;
    ret = avcodec_receive_frame(d->context, d->frame);
    if (ret == AVERROR(EAGAIN) || ret == AVERROR_INVALIDDATA) return STATUS_SUCCESS;
    if (ret < 0 || d->frame->format != AV_SAMPLE_FMT_S16 || d->frame->ch_layout.nb_channels != d->channels ||
        d->context->sample_rate != d->rate) return STATUS_UNSUCCESSFUL;
    d->output_pos = 0;
    d->output_size = d->frame->nb_samples * d->channels * sizeof(INT16);
    return STATUS_SUCCESS;
}

static NTSTATUS decoder_convert(void *args)
{
    struct decoder_convert_params *p = args;
    struct decoder *d = (struct decoder *)(UINT_PTR)p->handle;
    BYTE *dst = (BYTE *)(UINT_PTR)p->dst;
    NTSTATUS status;

    p->src_used = p->dst_used = 0;
    if (p->start && d->started && (status = reset_decoder(d))) return status;
    d->started = TRUE;
    if (p->src_size && (status = feed(d, (const BYTE *)(UINT_PTR)p->src, p->src_size))) return status;
    p->src_used = p->src_size;
    if (p->end) d->end = TRUE;
    while (p->dst_used < p->dst_size)
    {
        AVPacket packet = {0};
        int remaining = d->input->size - d->input_pos, used;

        if (d->output_pos < d->output_size)
        {
            unsigned int size = min(d->output_size - d->output_pos, p->dst_size - p->dst_used);
            memcpy(dst + p->dst_used, d->frame->data[0] + d->output_pos, size);
            p->dst_used += size;
            d->output_pos += size;
            continue;
        }
        if (!remaining && !d->end) break;
        used = av_parser_parse2(d->parser, d->context, &packet.data, &packet.size,
                                remaining ? d->input->data + d->input_pos : NULL, remaining,
                                AV_NOPTS_VALUE, AV_NOPTS_VALUE, 0);
        if (used < 0 || (remaining && !used && !packet.size)) return STATUS_UNSUCCESSFUL;
        d->input_pos += used;
        if (!remaining) d->end = FALSE; /* fixed MPEG decoders have no delayed frames */
        if (packet.size && (status = decode_packet(d, &packet))) return status;
    }
    return STATUS_SUCCESS;
}

const unixlib_entry_t __wine_unix_call_funcs[] = {decoder_open, decoder_close, decoder_convert};
C_ASSERT(ARRAY_SIZE(__wine_unix_call_funcs) == unix_decoder_count);

#ifdef _WIN64
/* PE zero-extends client addresses and keeps the opaque decoder handle at 64 bits. */
const unixlib_entry_t __wine_unix_call_wow64_funcs[] = {decoder_open, decoder_close, decoder_convert};
C_ASSERT(ARRAY_SIZE(__wine_unix_call_wow64_funcs) == unix_decoder_count);
#endif

#endif /* HAVE_FFMPEG */
