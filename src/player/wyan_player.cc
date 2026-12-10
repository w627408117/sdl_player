#include "player/wyan_player.h"
#include <SDL2/SDL.h>
#include <iostream>
#include "log/log.h"

using namespace wyan::player;

#define MAX_QUEUE_SIZE (5 * 1024 * 1024)
#define SDL_AUDIO_BUFFER_SIZE 1024

#define FF_REFRESH_EVENT (SDL_USEREVENT)
#define FF_QUIT_EVENT (SDL_USEREVENT + 1)

#define VIDEO_PICTURE_QUEUE_SIZE 3
#define SAMPLE_QUEUE_SIZE 9

#define VIDEO_PICTURE_QUEUE_SIZE 3
#define SAMPLE_QUEUE_SIZE 9
#define FRAME_QUEUE_SIZE FFMAX(SAMPLE_QUEUE_SIZE, VIDEO_PICTURE_QUEUE_SIZE)

#define AV_SYNC_THRESHOLD 0.01
#define AV_NOSYNC_THRESHOLD 10.0

enum
{
    AV_SYNC_AUDIO_MASTER,
    AV_SYNC_VIDEO_MASTER,
    AV_SYNC_EXTERNAL_MASTER,
};

typedef struct MyAVPacketList
{
    AVPacket *packet;
} MyAVPacketList;

typedef struct PacketQueue
{
    AVFifoBuffer *pkt_list;
    int nb_packets;
    int size;
    int64_t duration;
    SDL_mutex *mutex;
    SDL_cond *cond;
} PacketQueue;

typedef struct Frame
{
    AVFrame *frame;
    double pts;
    double duration;
    int64_t pos;
    int width;
    int height;
    int format;
    AVRational sar;
} Frame;

typedef struct FrameQueue
{
    Frame queue[FRAME_QUEUE_SIZE];
    int rindex;
    int windex;
    int size;
    int abort;

    SDL_mutex *mutex;
    SDL_cond *cond;
} FrameQueue;

typedef struct VideoState
{
    char *file_name;
    AVFormatContext *av_format_context;

    int av_sync_type;

    double audio_clock;
    double frame_timer;
    double frame_last_pts;
    double frame_last_delay;

    double video_clock;
    double video_current_pts;
    int64_t video_current_pts_time;

    int audio_index;
    AVStream *audio_st;
    AVCodecContext *audio_ctx;
    PacketQueue audioq;
    uint8_t *audio_buf;
    unsigned int audio_buf_size;
    unsigned int audio_buf_index;
    AVFrame audio_frame;
    AVPacket audio_pkt;
    uint8_t *audio_pkt_data;
    int audio_pkt_size;
    struct SwrContext *audio_swr_ctx;

    int video_index;
    AVStream *video_st;
    AVCodecContext *video_ctx;
    PacketQueue videoq;
    AVPacket video_pkt;
    struct SwsContext *sws_ctx;

    SDL_Texture *texture;

    FrameQueue pictq;

    int width, height, xleft, ytop;

    SDL_Thread *read_tid;
    SDL_Thread *decodec_tid;

    int quit;

} VideoState;

static const char *input_filename;
static const char *window_title;

static int default_width = 640;
static int default_height = 480;
static int screen_width = 0;
static int screen_height = 0;

static SDL_Window *win;
static SDL_Renderer *renderer;

static int is_full_screen = 0;
static int screen_left = SDL_WINDOWPOS_CENTERED;
static int screen_top = SDL_WINDOWPOS_CENTERED;

static int av_sync_type = AV_SYNC_AUDIO_MASTER;

static int packet_queue_init(PacketQueue *q)
{
    memset(q, 0, sizeof(PacketQueue));
    q->pkt_list = av_fifo_alloc(sizeof(MyAVPacketList));

    if (!q->pkt_list)
    {
        return AVERROR(ENOMEM);
    }

    q->mutex = SDL_CreateMutex();
    if (!q->mutex)
    {
        LOGD("player", "SDL_CreateMutex(): %s", SDL_GetError());
        return AVERROR(ENOMEM);
    }

    q->cond = SDL_CreateCond();
    if (!q->cond)
    {
        LOGD("player", "SDL_CreateCond(): %s", SDL_GetError());
        return AVERROR(ENOMEM);
    }

    return 0;
}

static int packet_queue_put_private(PacketQueue *q, AVPacket *pkt)
{
    MyAVPacketList pkt1;
    int ret = 0;

    pkt1.packet = pkt;
    ret = av_fifo_generic_write(q->pkt_list, &pkt1, sizeof(pkt1), nullptr);
    if (ret < 0)
    {
        return ret;
    }

    q->nb_packets++;
    q->size += pkt1.packet->size + sizeof(pkt1);
    q->duration += pkt1.packet->duration;
    SDL_CondSignal(q->cond);
    return 0;
}

static int packet_queue_put(PacketQueue *q, AVPacket *pkt)
{
    AVPacket *pkt1;
    int ret = 0;

    pkt1 = av_packet_alloc();
    if (!pkt1)
    {
        av_packet_unref(pkt1);
        return -1;
    }
    av_packet_move_ref(pkt1, pkt);

    SDL_LockMutex(q->mutex);
    ret = packet_queue_put_private(q, pkt1);
    SDL_UnlockMutex(q->mutex);

    if (ret < 0)
    {
        av_packet_free(&pkt);
    }

    return ret;
}

static int packet_queue_get(PacketQueue *q, AVPacket *pkt, int block)
{
    MyAVPacketList pkt1;
    int ret;

    SDL_LockMutex(q->mutex);
    for (;;)
    {
        ret = av_fifo_generic_read(q->pkt_list, &pkt1, sizeof(pkt1), nullptr);
        if (ret >= 0)
        {
            q->nb_packets--;
            q->size -= pkt1.packet->size + sizeof(pkt1);
            q->duration -= pkt1.packet->duration;
            av_packet_move_ref(pkt, pkt1.packet);
            av_packet_free(&pkt1.packet);
            ret = 1;
            break;
        }
        else if (!block)
        {
            ret = 0;
            break;
        }
        else
        {
            SDL_CondWait(q->cond, q->mutex);
        }
    }
    SDL_UnlockMutex(q->mutex);
    return ret;
}

static void packet_queue_flush(PacketQueue *q)
{
    MyAVPacketList pkt1;

    SDL_LockMutex(q->mutex);
    while (av_fifo_generic_read(q->pkt_list, &pkt1, sizeof(MyAVPacketList), nullptr) >= 0)
    {
        av_packet_free(&pkt1.packet);
    }
    q->nb_packets = 0;
    q->size = 0;
    q->duration = 0;
    SDL_UnlockMutex(q->mutex);
}

static void packet_queue_destroy(PacketQueue *q)
{
    packet_queue_flush(q);
    av_fifo_freep(&q->pkt_list);
    SDL_DestroyMutex(q->mutex);
    SDL_DestroyCond(q->cond);
}

static int frame_queue_init(FrameQueue *fq, int max_size)
{
    int i;
    memset(fq, 0, sizeof(fq));
    fq->mutex = SDL_CreateMutex();
    if (!fq->mutex)
    {
        LOGD("player", "SDL_CreateMutex Error: %s", SDL_GetError());
        return AVERROR(ENOMEM);
    }

    fq->cond = SDL_CreateCond();
    if (!fq->cond)
    {
        LOGD("player", "SDL_CreateCond Error: %s", SDL_GetError());
        return AVERROR(ENOMEM);
    }

    for (i = 0; i < VIDEO_PICTURE_QUEUE_SIZE; i++)
    {
        fq->queue[i].frame = av_frame_alloc();
        if (!fq->queue[i].frame)
        {
            return AVERROR(ENOMEM);
        }
    }

    return 0;
}

static void frame_queue_destory(FrameQueue *fq)
{
    int i;
    for (i = 0; i < VIDEO_PICTURE_QUEUE_SIZE; i++)
    {
        Frame *vp = &fq->queue[i];
        av_frame_unref(vp->frame);
        av_frame_free(&vp->frame);
    }
    SDL_DestroyMutex(fq->mutex);
    SDL_DestroyCond(fq->cond);
}

static void frame_queue_signal(FrameQueue *fq)
{
    SDL_LockMutex(fq->mutex);
    SDL_CondSignal(fq->cond);
    SDL_UnlockMutex(fq->mutex);
}

static Frame *frame_queue_peek(FrameQueue *fq)
{
    return &fq->queue[fq->rindex];
}

static Frame *frame_queue_peek_writable(FrameQueue *fq)
{
    SDL_LockMutex(fq->mutex);
    while (fq->size >= VIDEO_PICTURE_QUEUE_SIZE && !fq->abort)
    {
        SDL_CondWait(fq->cond, fq->mutex);
    }
    SDL_UnlockMutex(fq->mutex);

    return &fq->queue[fq->windex];
}

static void frame_queue_push(FrameQueue *fq)
{
    if (++fq->windex == VIDEO_PICTURE_QUEUE_SIZE)
    {
        fq->windex = 0;
    }

    SDL_LockMutex(fq->mutex);
    fq->size++;
    SDL_CondSignal(fq->cond);
    SDL_UnlockMutex(fq->mutex);
}

static void frame_queue_pop(FrameQueue *fq)
{
    Frame *vp = &fq->queue[fq->rindex];
    av_frame_unref(vp->frame);
    if (++fq->rindex == VIDEO_PICTURE_QUEUE_SIZE)
    {
        fq->rindex = 0;
    }
    SDL_LockMutex(fq->mutex);
    fq->size--;
    SDL_CondSignal(fq->cond);
    SDL_UnlockMutex(fq->mutex);
}

static void frame_queue_abort(FrameQueue *fq)
{
    SDL_LockMutex(fq->mutex);
    fq->abort = 1;
    SDL_CondSignal(fq->cond);
    SDL_UnlockMutex(fq->mutex);
}

double get_audio_clock(VideoState *is)
{
    double pts;
    int hw_buf_size, bytes_per_sec, n;

    pts = is->audio_clock;
    hw_buf_size = is->audio_buf_size - is->audio_buf_index;
    bytes_per_sec = 0;
    n = is->audio_ctx->channels * 2;
    if (is->audio_st)
    {
        bytes_per_sec = is->audio_ctx->sample_rate * n;
    }
    if (bytes_per_sec)
    {
        pts -= (double)hw_buf_size / bytes_per_sec;
    }
    return pts;
}

double get_video_clock(VideoState *is)
{
    double delta;
    delta = (av_gettime() - is->video_current_pts_time) / 1000000.0;
    return is->video_current_pts + delta;
}

double get_external_clock(VideoState *is)
{
    return av_gettime() / 1000000.0;
}

double get_master_clock(VideoState *is)
{
    if (is->av_sync_type == AV_SYNC_VIDEO_MASTER)
    {
        return get_video_clock(is);
    }
    else if (is->av_sync_type == AV_SYNC_AUDIO_MASTER)
    {
        return get_audio_clock(is);
    }
    else
    {
        return get_external_clock(is);
    }
}

double synchronized_video(VideoState *is, AVFrame *src_frame, double pts)
{
    double frame_delay = 0;

    if (pts != 0)
    {
        is->video_clock = pts;
    }
    else
    {
        pts = is->video_clock;
    }

    frame_delay = av_q2d(is->video_ctx->time_base);
    frame_delay += src_frame->repeat_pict * (frame_delay * 0.5);
    is->video_clock += frame_delay;
    return pts;
}

static void calculate_display_rect(SDL_Rect *rect, int src_xleft, int src_ytop, int src_width, int src_height,
                                   int pic_width, int pic_height, AVRational pic_sar)
{
    AVRational aspect_ratio = pic_sar;
    int64_t width, height, x, y;

    if (av_cmp_q(aspect_ratio, av_make_q(0, 1)) <= 0)
    {
        aspect_ratio = av_make_q(1, 1);
    }

    height = src_height;
    width = av_rescale(height, aspect_ratio.num, aspect_ratio.den) & ~1;
    if (width > src_width)
    {
        width = src_width;
        height = av_rescale(width, aspect_ratio.den, aspect_ratio.num) & ~1;
    }

    x = (src_width - width) / 2;
    y = (src_height - height) / 2;
    rect->x = src_xleft + x;
    rect->y = src_ytop + y;
    rect->w = FFMAX((int)width, 1);
    rect->h = FFMAX((int)height, 1);
}

static void set_default_window_size(int width, int height, AVRational sar)
{
    SDL_Rect rect;
    int max_width = screen_width ? screen_width : INT_MAX;
    int max_height = screen_height ? screen_height : INT_MAX;

    if (max_width == INT_MAX && max_height == INT_MAX)
    {
        max_height = height;
    }

    calculate_display_rect(&rect, 0, 0, max_width, max_height, width, height, sar);
    default_width = rect.w;
    default_height = rect.h;
}

int audio_decode_frame(VideoState *is)
{
    int ret = -1;
    int data_size = 0;

    int len1, len2;

    for (;;)
    {
        if (packet_queue_get(&is->audioq, &is->audio_pkt, 0) <= 0)
        {
            LOGD("player", "Could not get packet from audio queue");
            break;
        }

        ret = avcodec_send_packet(is->audio_ctx, &is->audio_pkt);
        av_packet_unref(&is->audio_pkt);
        if (ret < 0)
        {
            LOGD("player", "Failed to send pkt to decoder!");
            goto _OUT;
        }

        while (ret >= 0)
        {
            ret = avcodec_receive_frame(is->audio_ctx, &is->audio_frame);
            if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF)
            {
                break;
            }
            else if (ret < 0)
            {
                LOGD("player", "Failed to receive frame from decoder!");
                goto _OUT;
            }

            if (!is->audio_swr_ctx)
            {
                uint64_t in_ch_layout = is->audio_ctx->channel_layout;
                uint64_t out_ch_layout = in_ch_layout;

                if (is->audio_ctx->sample_fmt != AV_SAMPLE_FMT_S16)
                {
                    swr_alloc_set_opts(is->audio_swr_ctx, out_ch_layout,
                                       AV_SAMPLE_FMT_S16, is->audio_ctx->sample_rate, in_ch_layout,
                                       is->audio_ctx->sample_fmt, is->audio_ctx->sample_rate, 0, nullptr);

                    swr_init(is->audio_swr_ctx);
                }
            }

            if (is->audio_swr_ctx)
            {
                const uint8_t **in = (const uint8_t **)is->audio_frame.extended_data;
                uint8_t **out = &is->audio_buf;
                int out_count = is->audio_frame.nb_samples + 256;
                int out_size = av_samples_get_buffer_size(nullptr, is->audio_frame.channels, out_count, AV_SAMPLE_FMT_S16, 0);
                len2 = swr_convert(is->audio_swr_ctx, out, out_count, in, is->audio_frame.channels);
                data_size = len2 * is->audio_frame.channels * av_get_bytes_per_sample(AV_SAMPLE_FMT_S16);
            }

            if (!isnan(is->audio_frame.pts))
            {
                is->audio_clock = is->audio_frame.pts + (double)is->audio_frame.nb_samples / is->audio_frame.sample_rate;
            }
            else
            {
                is->audio_clock = NAN;
            }
            av_frame_unref(&is->audio_frame);
            return data_size;
        }
    }

_OUT:
    return ret;
}

void sdl_auido_callback(void *userdata, Uint8 *stream, int len)
{
    VideoState *is = (VideoState *)userdata;
    int len1 = 0;
    int audio_size = 0;

    while (len > 0)
    {
        if (is->audio_buf_index >= is->audio_buf_size)
        {
            audio_size = audio_decode_frame(is);
            if (audio_size < 0)
            {
                is->audio_buf_size = SDL_AUDIO_BUFFER_SIZE;
                is->audio_buf = nullptr;
            }
            else
            {
                is->audio_buf_size = audio_size;
            }
            is->audio_buf_index = 0;
        }

        len1 = is->audio_buf_size - is->audio_buf_index;
        if (len1 > len)
        {
            len1 = len;
        }

        if (is->audio_buf)
        {
            memcpy(stream, (uint8_t *)is->audio_buf + is->audio_buf_index, len1);
        }
        else
        {
            memset(stream, 0, len1);
        }

        len -= len1;
        stream += len1;
        is->audio_buf_index += len1;
    }
}

static Uint32 sdl_refresh_timer_cb(Uint32 interval, void *opaque)
{
    SDL_Event event;
    event.type = FF_REFRESH_EVENT;
    event.user.data1 = opaque;
    SDL_PushEvent(&event);
    return 0;
}

static void schedule_refresh(VideoState *is, int delay)
{
    SDL_AddTimer(delay, sdl_refresh_timer_cb, is);
}

static int video_open(VideoState *is)
{
    int w, h;

    w = screen_width ? screen_width : default_width;
    h = screen_height ? screen_height : default_height;

    if (!window_title)
    {
        window_title = input_filename;
    }

    SDL_SetWindowTitle(win, window_title);
    SDL_SetWindowSize(win, w, h);
    SDL_SetWindowPosition(win, screen_left, screen_top);

    if (is_full_screen)
    {
        SDL_SetWindowFullscreen(win, SDL_WINDOW_FULLSCREEN_DESKTOP);
    }
    SDL_ShowWindow(win);

    is->width = w;
    is->height = h;

    return 0;
}

static void video_display(VideoState *is)
{
    Frame *vp = nullptr;
    AVFrame *frame = nullptr;

    SDL_Rect rect;

    if (!is->width)
    {
        video_open(is);
    }

    vp = frame_queue_peek(&is->pictq);
    frame = vp->frame;

    if (!is->texture)
    {
        int width = frame->width;
        int height = frame->height;

        Uint32 pixformat = SDL_PIXELFORMAT_IYUV;

        is->texture = SDL_CreateTexture(renderer, pixformat, SDL_TEXTUREACCESS_STREAMING, width, height);
        if (is->texture)
        {
            LOGD("player", "Failed to alloct texture, NO MEMORY!");
            return;
        }
    }

    calculate_display_rect(&rect, is->xleft, is->ytop, is->width, is->height, vp->width, vp->height, vp->sar);

    SDL_UpdateYUVTexture(is->texture,
                         NULL,
                         frame->data[0], frame->linesize[0],
                         frame->data[1], frame->linesize[1],
                         frame->data[2], frame->linesize[2]);

    SDL_RenderClear(renderer);
    SDL_RenderCopy(renderer, is->texture, nullptr, &rect);
    SDL_RenderPresent(renderer);

    frame_queue_pop(&is->pictq);
}

void video_refresh_timer(void *userdata)
{
    VideoState *is = (VideoState *)userdata;
    Frame *vp = nullptr;

    double actual_delay, delay, sync_threshold, ref_clock, diff;

    if (is->video_st)
    {
        if (is->pictq.size == 0)
        {
            schedule_refresh(is, 1);
        }
        else
        {
            vp = frame_queue_peek(&is->pictq);
            is->video_current_pts = vp->pts;
            is->video_current_pts_time = av_gettime();
            if (is->frame_last_pts == 0)
            {
                delay = 0;
            }
            else
            {
                delay = vp->pts - is->frame_last_pts;
            }

            if (delay <= 0 || delay >= 1.0)
            {
                delay = is->frame_last_delay;
            }

            is->frame_last_delay = delay;
            is->frame_last_pts = vp->pts;

            if (is->av_sync_type != AV_SYNC_VIDEO_MASTER)
            {
                ref_clock = get_master_clock(is);
                diff = vp->pts - ref_clock;

                sync_threshold = (delay > AV_SYNC_THRESHOLD) ? delay : AV_SYNC_THRESHOLD;
                if (fabs(diff) < AV_NOSYNC_THRESHOLD)
                {
                    if (diff <= -sync_threshold)
                    {
                        delay = 0;
                    }
                    else if (diff >= sync_threshold)
                    {
                        delay = 2 * delay;
                    }
                }
            }

            is->frame_timer += delay;
            actual_delay = is->frame_timer - (av_gettime() / 1000000.0);
            if (actual_delay < 0.010)
            {
                actual_delay = 0.010;
            }

            schedule_refresh(is, (int)(actual_delay * 1000 + 0.5));
            video_display(is);
        }
    }
    else
    {
        schedule_refresh(is, 100);
    }
}

static int queue_picutre(VideoState *is, AVFrame *src_frame, double pts, double duration, int64_t pos)
{
    Frame *vp;

#if defined(DEBUG_SYNC)
    LOGD("player", "frame_type=%c pts=%0.3f\n",
         av_get_picture_type_char(src_frame->pict_type), pts);
#endif
    if (!(vp = frame_queue_peek_writable(&is->pictq)))
    {
        return -1;
    }

    vp->sar = src_frame->sample_aspect_ratio;
    vp->width = src_frame->width;
    vp->height = src_frame->height;
    vp->format = src_frame->format;

    vp->pts = pts;
    vp->duration = duration;
    vp->pos = pos;

    av_frame_move_ref(vp->frame, src_frame);
    frame_queue_push(&is->pictq);
    return 0;
}

int decode_thread(void *arg)
{
    int ret = -1;

    double pts;
    double duration;

    VideoState *is = (VideoState *)arg;
    AVFrame *video_frame = nullptr;
    Frame *vp = nullptr;

    AVRational tb = is->video_st->time_base;
    AVRational frame_rate = av_guess_frame_rate(is->av_format_context, is->video_st, nullptr);

    video_frame = av_frame_alloc();

    for (;;)
    {
        if (is->quit)
        {
            break;
        }

        if (packet_queue_get(&is->videoq, &is->video_pkt, 0) <= 0)
        {
            LOGD("player", "video delay 10 ms");
            SDL_Delay(10);
            continue;
        }

        ret = avcodec_send_packet(is->video_ctx, &is->video_pkt);
        av_packet_unref(&is->video_pkt);
        if (ret < 0)
        {
            LOGD("player", "Failed to send pkt to video decoder!");
            goto _ERROR;
        }

        while (ret >= 0)
        {
            ret = avcodec_receive_frame(is->video_ctx, video_frame);
            if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF)
            {
                break;
            }
            else if (ret < 0)
            {
                LOGD("player", "Failed to receive frame from video decoder!");
                ret = -1;
                goto _ERROR;
            }

            duration = (frame_rate.num && frame_rate.den ? av_q2d((AVRational){frame_rate.den, frame_rate.num}) : 0);
            pts = (video_frame->pts == AV_NOPTS_VALUE) ? NAN : video_frame->pts * av_q2d(tb);
            pts = synchronized_video(is, video_frame, pts);

            queue_picutre(is, video_frame, pts, duration, video_frame->pkt_pos);
            av_frame_unref(video_frame);
        }
    }

    ret = 0;

_ERROR:
    av_frame_free(&video_frame);
    return ret;
}

static int audio_open(void *opaque, uint64_t channl_layout, int wanted_nb_channels, int wanted_sample_rate)
{
    SDL_AudioSpec wanted_spec, spec;

    wanted_spec.freq = wanted_sample_rate;
    wanted_spec.format = AUDIO_S16SYS;
    wanted_spec.channels = wanted_nb_channels;
    wanted_spec.silence = 0;
    wanted_spec.samples = SDL_AUDIO_BUFFER_SIZE;
    wanted_spec.callback = sdl_auido_callback;
    wanted_spec.userdata = (void *)opaque;

    LOGD("player", "wanted spec: channels:%d, sample_fmt:%d, sample_rate:%d", wanted_nb_channels, AUDIO_S16SYS, wanted_sample_rate);

    if (SDL_OpenAudio(&wanted_spec, &spec) < 0)
    {
        LOGD("player", "SDL_OpenAudio: %s", SDL_GetError());
        return -1;
    }

    return spec.size;
}

int stream_component_open(VideoState *is, int stream_index)
{
    int ret = -1;

    AVFormatContext *ic = is->av_format_context;
    AVCodecContext *avctx = nullptr;
    const AVCodec *codec = nullptr;

    int sample_rate;
    uint64_t channel_layout = -0;

    AVStream *st = nullptr;
    AVCodecID codec_id;

    if (stream_index < 0 || stream_index >= ic->nb_streams)
    {
        return -1;
    }

    st = ic->streams[stream_index];
    codec_id = st->codecpar->codec_id;

    codec = avcodec_find_decoder(codec_id);
    avctx = avcodec_alloc_context3(codec);
    if (!avctx)
    {
        LOGD("player", "Failed to alloc avctx, NO MEMORY!");
        goto _ERROR;
    }

    ret = avcodec_parameters_to_context(avctx, st->codecpar);
    if (ret < 0)
    {
        LOGD("player", "Couldn't copy codec parameters to codec context!");
        goto _ERROR;
    }

    ret = avcodec_open2(avctx, codec, nullptr);
    if (ret < 0)
    {
        LOGD("player", "Failed to bind codecCtx and codec!");
        goto _ERROR;
    }

    switch (avctx->codec_type)
    {
    case AVMEDIA_TYPE_AUDIO:
        sample_rate = avctx->sample_rate;
        channel_layout = avctx->channel_layout;

        ret = audio_open(is, channel_layout, avctx->channels, sample_rate);
        if (ret < 0)
        {
            LOGD("player", "Failed to open audio device!");
            goto _ERROR;
        }

        is->audio_buf_size = 0;
        is->audio_buf_index = 0;
        is->audio_st = st;
        is->audio_index = stream_index;
        is->audio_ctx = avctx;
        SDL_PauseAudio(0);
        break;
    case AVMEDIA_TYPE_VIDEO:
        is->video_index = stream_index;
        is->video_st = st;
        is->video_ctx = avctx;
        is->frame_timer = (double)av_gettime() / 1000000.0;
        is->frame_last_delay = 40e-3;
        is->video_current_pts_time = av_gettime();

        is->decodec_tid = SDL_CreateThread(decode_thread, "decode_thread", is);
        break;
    default:
        LOGD("player", "Unknow Codec Type: %d", avctx->codec_type);
        break;
    }

    ret = 0;
    goto _END;
_ERROR:
    if (avctx)
    {
        avcodec_free_context(&avctx);
    }
_END:
    return ret;
}

int read_thread(void *arg)
{
    Uint32 pixformat;
    int ret = -1;

    int video_index = -1;
    int audio_index = -1;

    VideoState *is = (VideoState *)arg;
    AVFormatContext *ic = nullptr;
    AVPacket *pkt = nullptr;

    pkt = av_packet_alloc();
    if (!pkt)
    {
        LOGD("player", "NO MEMORY");
        goto _ERROR;
    }

    if ((ret = avformat_open_input(&ic, is->file_name, nullptr, nullptr)) < 0)
    {
        char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        LOGD("player", "Could not open file: %s, %d(%s)", is->file_name, ret, buffer);
        goto _ERROR;
    }

    is->av_format_context = ic;

    if (avformat_find_stream_info(ic, nullptr) < 0)
    {
        LOGD("player", "Couldn't find stream information");
        goto _ERROR;
    }

    for (int i = 0; i < ic->nb_streams; i++)
    {
        AVStream *st = ic->streams[i];
        enum AVMediaType type = st->codecpar->codec_type;
        if (type == AVMEDIA_TYPE_VIDEO && video_index < 0)
        {
            video_index = i;
        }

        if (type == AVMEDIA_TYPE_AUDIO && audio_index < 0)
        {
            audio_index = i;
        }

        if (video_index > -1 && audio_index > -1)
        {
            break;
        }
    }

    if (video_index < 0 || audio_index < 0)
    {
        LOGD("player", "the file must be contains audio and video stream!");
        goto _ERROR;
    }

    if (audio_index >= 0)
    {
        stream_component_open(is, audio_index);
    }

    if (video_index >= 0)
    {
        AVStream *st = ic->streams[video_index];
        AVCodecParameters *codecpar = st->codecpar;
        AVRational sar = av_guess_sample_aspect_ratio(ic, st, nullptr);
        if (codecpar->width)
        {
            set_default_window_size(codecpar->width, codecpar->height, sar);
        }
        stream_component_open(is, video_index);
    }

    for (;;)
    {
        if (is->quit)
        {
            ret = -1;
            goto _ERROR;
        }

        if (is->audioq.size > MAX_QUEUE_SIZE || is->videoq.size > MAX_QUEUE_SIZE)
        {
            SDL_Delay(10);
            continue;
        }

        ret = av_read_frame(is->av_format_context, pkt);
        if (ret < 0)
        {
            if (is->av_format_context->pb->error == 0)
            {
                SDL_Delay(100);
                continue;
            }
            else
            {
                break;
            }
        }

        if (pkt->stream_index == is->video_index)
        {
            packet_queue_put(&is->videoq, pkt);
        }
        else if (pkt->stream_index == is->audio_index)
        {
            packet_queue_put(&is->audioq, pkt);
        }
        else
        {
            av_packet_unref(pkt);
        }
    }

    while (!is->quit)
    {
        SDL_Delay(100);
    }
    ret = 0;

_ERROR:
    if (pkt)
    {
        av_packet_free(&pkt);
    }

    if (ret != 0)
    {
        SDL_Event event;
        event.type = FF_QUIT_EVENT;
        event.user.data1 = is;
        SDL_PushEvent(&event);
    }

    return ret;
}

static void stream_component_close(VideoState *is, int stream_index)
{
    AVFormatContext *ic = is->av_format_context;
    AVCodecParameters *codecpar;

    if (stream_index < 0 || stream_index >= ic->nb_streams)
    {
        return;
    }

    codecpar = ic->streams[stream_index]->codecpar;

    switch (codecpar->codec_type)
    {
    case AVMEDIA_TYPE_AUDIO:
        SDL_CloseAudio();
        swr_free(&is->audio_swr_ctx);
        av_free(&is->audio_buf);
        is->audio_buf = nullptr;
        break;
    case AVMEDIA_TYPE_VIDEO:
        frame_queue_abort(&is->pictq);
        frame_queue_signal(&is->pictq);
        SDL_WaitThread(is->decodec_tid, nullptr);
        is->decodec_tid = nullptr;
        break;
    default:
        break;
    }
}

static void stream_close(VideoState *is)
{
    SDL_WaitThread(is->read_tid, nullptr);

    if (is->audio_index >= 0)
    {
        stream_component_close(is, is->audio_index);
    }

    if (is->video_index >= 0)
    {
        stream_component_close(is, is->video_index);
    }

    avformat_close_input(&is->av_format_context);

    packet_queue_destroy(&is->videoq);
    packet_queue_destroy(&is->audioq);

    frame_queue_destory(&is->pictq);

    av_free(is->file_name);
    if (is->texture)
    {
        SDL_DestroyTexture(is->texture);
    }

    av_free(is);
}

static VideoState *stream_open(const char *filename)
{
    VideoState *is;

    is = (VideoState *)av_mallocz(sizeof(VideoState));
    if (!is)
    {
        LOGD("player", "NO MEMORY");
        return nullptr;
    }

    is->audio_index = is->video_index = -1;
    is->file_name = av_strdup(filename);
    if (!is->file_name)
    {
        goto _ERROR;
    }

    is->ytop = 0;
    is->xleft = 0;

    if (packet_queue_init(&is->videoq) < 0 || packet_queue_init(&is->audioq) < 0)
    {
        goto _ERROR;
    }

    if (frame_queue_init(&is->pictq, VIDEO_PICTURE_QUEUE_SIZE) < 0)
    {
        goto _ERROR;
    }

    is->av_sync_type = av_sync_type;

    is->read_tid = SDL_CreateThread(read_thread, "read_thread", is);
    if (!is->read_tid)
    {
        LOGD("player", "SDL_CreateThread(): %s", SDL_GetError());
        goto _ERROR;
    }

    schedule_refresh(is, 40);
    return is;

_ERROR:
    stream_close(is);
    return nullptr;
}

static void do_exit(VideoState *is)
{
    if (is)
    {
        stream_close(is);
    }

    if (renderer)
    {
        SDL_DestroyRenderer(renderer);
    }

    if (win)
    {
        SDL_DestroyWindow(win);
    }

    SDL_Quit();
    LOGD("player", "quit");
    exit(0);
}

static void sdl_event_loop(VideoState *is)
{
    SDL_Event event;
    for (;;)
    {
        SDL_WaitEvent(&event);
        switch (event.type)
        {
        case FF_QUIT_EVENT:
            break;
        case SDL_QUIT:
            is->quit = 1;
            do_exit(is);
            break;
        case FF_REFRESH_EVENT:
            video_refresh_timer(event.user.data1);
            break;
        default:
            break;
        }
    }
}

int WyanPlayer::play(const std::string &file_path)
{
    int ret = 0;
    int flags = 0;
    VideoState *is;

    av_log_set_level(AV_LOG_DEBUG);

    flags = SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER;
    if (SDL_Init(flags))
    {
        LOGD("player", "Could not initialize SDL - %s", SDL_GetError());
        exit(1);
    }

    win = SDL_CreateWindow("Media Player",
                           SDL_WINDOWPOS_UNDEFINED,
                           SDL_WINDOWPOS_UNDEFINED,
                           default_width, default_height,
                           SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);

    if (win)
    {
        renderer = SDL_CreateRenderer(win, -1, 0);
    }

    if (!win || !renderer)
    {
        LOGD("player", "Failed to create window or renderer");
        do_exit(nullptr);
    }

    is = stream_open(file_path.c_str());
    if (!is)
    {
        LOGD("player", "Failed to initialize VideoState!");
        do_exit(nullptr);
    }

    sdl_event_loop(is);

    return ret;
}