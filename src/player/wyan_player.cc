#include "player/wyan_player.h"
#include <SDL2/SDL.h>
#include <iostream>
#include <cmath>
#include <cstring>
#include <cstdint>
#include "log/log.h"

using namespace wyan::player;

#define MAX_QUEUE_SIZE (5 * 1024 * 1024)
#define SDL_AUDIO_BUFFER_SIZE 1024

#define FF_REFRESH_EVENT (SDL_USEREVENT)
#define FF_QUIT_EVENT (SDL_USEREVENT + 1)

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
    AVFrame *audio_frame;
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

    SDL_atomic_t quit;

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
    if (!q) return AVERROR(EINVAL);
    memset(q, 0, sizeof(*q));

    // FFmpeg 4.2.7: AVFifoBuffer 不会自动扩容，先分配若干节点，写入时仍需检查空间。
    q->pkt_list = av_fifo_alloc(sizeof(MyAVPacketList) * 16);
    if (!q->pkt_list)
        return AVERROR(ENOMEM);

    q->mutex = SDL_CreateMutex();
    if (!q->mutex) {
        av_fifo_freep(&q->pkt_list);
        return AVERROR(ENOMEM);
    }

    q->cond = SDL_CreateCond();
    if (!q->cond) {
        SDL_DestroyMutex(q->mutex);
        q->mutex = nullptr;
        av_fifo_freep(&q->pkt_list);
        return AVERROR(ENOMEM);
    }
    return 0;
}

static int packet_queue_put_private(PacketQueue *q, AVPacket *pkt)
{
    if (!q || !q->pkt_list || !pkt)
        return AVERROR(EINVAL);

    MyAVPacketList node;
    node.packet = pkt;

    int used = av_fifo_size(q->pkt_list);
    int space = av_fifo_space(q->pkt_list);
    if (used < 0 || space < 0)
        return AVERROR_INVALIDDATA;

    if (space < (int)sizeof(node)) {
        int capacity = used + space;
        int new_capacity = FFMAX(capacity * 2, used + (int)sizeof(node));
        int ret = av_fifo_realloc2(q->pkt_list, new_capacity);
        if (ret < 0)
            return ret;
    }

    int ret = av_fifo_generic_write(q->pkt_list, &node, sizeof(node), nullptr);
    if (ret < 0)
        return ret;

    q->nb_packets++;
    q->size += pkt->size + (int)sizeof(node);
    q->duration += pkt->duration;
    SDL_CondSignal(q->cond);
    return 0;
}

static int packet_queue_put(PacketQueue *q, AVPacket *pkt)
{
    if (!q || !q->mutex || !pkt)
        return AVERROR(EINVAL);

    AVPacket *owned_pkt = av_packet_alloc();
    if (!owned_pkt)
        return AVERROR(ENOMEM);

    // 将 pkt 的引用移动到队列自己的 AVPacket；调用者的 pkt 可继续复用。
    av_packet_move_ref(owned_pkt, pkt);

    SDL_LockMutex(q->mutex);
    int ret = packet_queue_put_private(q, owned_pkt);
    SDL_UnlockMutex(q->mutex);

    if (ret < 0) {
        // 只能释放本函数分配的 owned_pkt，不能释放调用者传入的 pkt。
        av_packet_free(&owned_pkt);
    }
    return ret;
}

static int packet_queue_get(PacketQueue *q, AVPacket *pkt, int block)
{
    if (!q || !q->mutex || !q->pkt_list || !pkt)
        return AVERROR(EINVAL);

    MyAVPacketList node = {};
    int ret = 0;

    SDL_LockMutex(q->mutex);
    for (;;) {
        int fifo_bytes = av_fifo_size(q->pkt_list);

        // 不能在空 FIFO 上直接 generic_read；先确认有完整节点。
        if (fifo_bytes >= (int)sizeof(node)) {
            ret = av_fifo_generic_read(q->pkt_list, &node, sizeof(node), nullptr);
            if (ret < 0) {
                SDL_UnlockMutex(q->mutex);
                return ret;
            }

            if (!node.packet) {
                // FIFO 节点本身已异常，避免空指针解引用和计数继续下溢。
                LOGD("player", "packet_queue_get: FIFO node contains null AVPacket");
                SDL_UnlockMutex(q->mutex);
                return AVERROR_INVALIDDATA;
            }

            q->nb_packets--;
            q->size -= node.packet->size + (int)sizeof(node);
            q->duration -= node.packet->duration;

            av_packet_move_ref(pkt, node.packet);
            av_packet_free(&node.packet);
            ret = 1;
            break;
        }

        // 队列计数与 FIFO 字节数不一致时，记录异常；不允许 nb_packets 下溢。
        if (q->nb_packets != 0) {
            LOGD("player", "packet queue inconsistent: nb_packets=%d fifo_bytes=%d",
                 q->nb_packets, fifo_bytes);
        }

        if (!block) {
            ret = 0;
            break;
        }
        SDL_CondWait(q->cond, q->mutex);
    }

    SDL_UnlockMutex(q->mutex);
    return ret;
}

static void packet_queue_flush(PacketQueue *q)
{
    if (!q || !q->mutex || !q->pkt_list)
        return;

    MyAVPacketList node = {};
    SDL_LockMutex(q->mutex);
    while (av_fifo_size(q->pkt_list) >= (int)sizeof(node)) {
        int ret = av_fifo_generic_read(q->pkt_list, &node, sizeof(node), nullptr);
        if (ret < 0)
            break;
        if (node.packet)
            av_packet_free(&node.packet);
        node.packet = nullptr;
    }
    q->nb_packets = 0;
    q->size = 0;
    q->duration = 0;
    SDL_UnlockMutex(q->mutex);
}

static void packet_queue_destroy(PacketQueue *q)
{
    if (!q) return;
    packet_queue_flush(q);
    if (q->pkt_list)
        av_fifo_freep(&q->pkt_list);
    if (q->mutex)
        SDL_DestroyMutex(q->mutex);
    if (q->cond)
        SDL_DestroyCond(q->cond);
    q->mutex = nullptr;
    q->cond = nullptr;
}

static int frame_queue_init(FrameQueue *fq, int max_size)
{
    if (!fq) return AVERROR(EINVAL);
    memset(fq, 0, sizeof(*fq));

    if (max_size <= 0 || max_size > FRAME_QUEUE_SIZE)
        max_size = FRAME_QUEUE_SIZE;

    fq->mutex = SDL_CreateMutex();
    if (!fq->mutex)
        return AVERROR(ENOMEM);

    fq->cond = SDL_CreateCond();
    if (!fq->cond) {
        SDL_DestroyMutex(fq->mutex);
        fq->mutex = nullptr;
        return AVERROR(ENOMEM);
    }

    for (int i = 0; i < max_size; ++i) {
        fq->queue[i].frame = av_frame_alloc();
        if (!fq->queue[i].frame) {
            for (int j = 0; j < i; ++j)
                av_frame_free(&fq->queue[j].frame);
            SDL_DestroyCond(fq->cond);
            SDL_DestroyMutex(fq->mutex);
            fq->cond = nullptr;
            fq->mutex = nullptr;
            return AVERROR(ENOMEM);
        }
    }
    return 0;
}

static void frame_queue_destory(FrameQueue *fq)
{
    if (!fq) return;
    for (int i = 0; i < FRAME_QUEUE_SIZE; ++i)
        av_frame_free(&fq->queue[i].frame);
    if (fq->mutex) SDL_DestroyMutex(fq->mutex);
    if (fq->cond) SDL_DestroyCond(fq->cond);
    fq->mutex = nullptr;
    fq->cond = nullptr;
}

static void frame_queue_signal(FrameQueue *fq)
{
    SDL_LockMutex(fq->mutex);
    SDL_CondBroadcast(fq->cond);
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
        SDL_CondWait(fq->cond, fq->mutex);

    if (fq->abort) {
        SDL_UnlockMutex(fq->mutex);
        return nullptr;
    }

    Frame *frame = &fq->queue[fq->windex];
    SDL_UnlockMutex(fq->mutex);
    return frame;
}

static void frame_queue_push(FrameQueue *fq)
{
    SDL_LockMutex(fq->mutex);
    if (++fq->windex == VIDEO_PICTURE_QUEUE_SIZE)
        fq->windex = 0;
    fq->size++;
    SDL_CondBroadcast(fq->cond);
    SDL_UnlockMutex(fq->mutex);
}

static void frame_queue_pop(FrameQueue *fq)
{
    SDL_LockMutex(fq->mutex);
    Frame *vp = &fq->queue[fq->rindex];
    SDL_UnlockMutex(fq->mutex);

    av_frame_unref(vp->frame);

    SDL_LockMutex(fq->mutex);
    if (++fq->rindex == VIDEO_PICTURE_QUEUE_SIZE)
        fq->rindex = 0;
    if (fq->size > 0)
        fq->size--;
    SDL_CondBroadcast(fq->cond);
    SDL_UnlockMutex(fq->mutex);
}

static void frame_queue_abort(FrameQueue *fq)
{
    SDL_LockMutex(fq->mutex);
    fq->abort = 1;
    SDL_CondBroadcast(fq->cond);
    SDL_UnlockMutex(fq->mutex);
}

double get_audio_clock(VideoState *is)
{
    double pts;
    int hw_buf_size, bytes_per_sec, n;

    if (!is || !is->audio_ctx || !is->audio_st)
        return NAN;

    pts = is->audio_clock;
    hw_buf_size = (int)is->audio_buf_size - (int)is->audio_buf_index;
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
    if (is->av_sync_type == AV_SYNC_VIDEO_MASTER || !is->video_st && !is->audio_st)
    {
        return get_video_clock(is);
    }
    else if (is->av_sync_type == AV_SYNC_AUDIO_MASTER)
    {
        return is->audio_st ? get_audio_clock(is) : get_video_clock(is);
    }
    else
    {
        return get_external_clock(is);
    }
}

double synchronized_video(VideoState *is, AVFrame *src_frame, double pts)
{
    double frame_delay = 0;

    if (!isnan(pts))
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

static int audio_decode_frame(VideoState *is)
{
    if (!is || !is->audio_ctx || !is->audio_frame)
        return AVERROR(EINVAL);

    for (;;) {
        int ret = packet_queue_get(&is->audioq, &is->audio_pkt, 0);
        if (ret <= 0)
            return -1;

        ret = avcodec_send_packet(is->audio_ctx, &is->audio_pkt);
        av_packet_unref(&is->audio_pkt);
        if (ret < 0) {
            LOGD("player", "avcodec_send_packet(audio) failed: %d", ret);
            continue;
        }

        for (;;) {
            ret = avcodec_receive_frame(is->audio_ctx, is->audio_frame);
            if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF)
                break;
            if (ret < 0) {
                LOGD("player", "avcodec_receive_frame(audio) failed: %d", ret);
                return ret;
            }

            int channels = is->audio_frame->channels;
            if (channels <= 0) {
                av_frame_unref(is->audio_frame);
                return AVERROR_INVALIDDATA;
            }
            int sample_rate = is->audio_frame->sample_rate > 0
                                  ? is->audio_frame->sample_rate
                                  : is->audio_ctx->sample_rate;
            uint64_t in_layout = is->audio_frame->channel_layout;
            if (!in_layout)
                in_layout = av_get_default_channel_layout(channels);
            uint64_t out_layout = in_layout;

            if (!is->audio_swr_ctx) {
                is->audio_swr_ctx = swr_alloc_set_opts(
                    nullptr,
                    out_layout, AV_SAMPLE_FMT_S16, sample_rate,
                    in_layout, (AVSampleFormat)is->audio_frame->format,
                    sample_rate, 0, nullptr);

                if (!is->audio_swr_ctx) {
                    av_frame_unref(is->audio_frame);
                    return AVERROR(ENOMEM);
                }
                ret = swr_init(is->audio_swr_ctx);
                if (ret < 0) {
                    swr_free(&is->audio_swr_ctx);
                    av_frame_unref(is->audio_frame);
                    return ret;
                }
            }

            int64_t delay = swr_get_delay(is->audio_swr_ctx, sample_rate);
            int out_count = (int)av_rescale_rnd(
                delay + is->audio_frame->nb_samples,
                sample_rate, sample_rate, AV_ROUND_UP);
            if (out_count <= 0)
                out_count = is->audio_frame->nb_samples + 32;

            av_freep(&is->audio_buf);
            int line_size = 0;
            ret = av_samples_alloc(&is->audio_buf, &line_size, channels,
                                   out_count, AV_SAMPLE_FMT_S16, 1);
            if (ret < 0) {
                av_frame_unref(is->audio_frame);
                return ret;
            }

            uint8_t *out_planes[1] = { is->audio_buf };
            const uint8_t **in_planes =
                (const uint8_t **)is->audio_frame->extended_data;

            // swr_convert 的输入数量是样本数，不是声道数。
            int converted = swr_convert(is->audio_swr_ctx, out_planes, out_count,
                                        in_planes, is->audio_frame->nb_samples);
            if (converted < 0) {
                av_freep(&is->audio_buf);
                av_frame_unref(is->audio_frame);
                return converted;
            }

            int data_size = av_samples_get_buffer_size(
                nullptr, channels, converted, AV_SAMPLE_FMT_S16, 1);
            if (data_size < 0) {
                av_freep(&is->audio_buf);
                av_frame_unref(is->audio_frame);
                return data_size;
            }

            if (is->audio_frame->pts != AV_NOPTS_VALUE) {
                is->audio_clock = is->audio_frame->pts *
                                  av_q2d(is->audio_st->time_base) +
                                  (double)is->audio_frame->nb_samples / sample_rate;
            } else {
                is->audio_clock = NAN;
            }

            av_frame_unref(is->audio_frame);
            return data_size;
        }
    }
}

void sdl_auido_callback(void *userdata, Uint8 *stream, int len)
{
    VideoState *is = (VideoState *)userdata;
    if (!is || !stream || len <= 0) return;

    while (len > 0) {
        if (is->audio_buf_index >= is->audio_buf_size) {
            int audio_size = audio_decode_frame(is);
            if (audio_size <= 0 || !is->audio_buf) {
                // 暂时没有可播放数据，输出静音并返回，避免 0 长度数据导致死循环。
                memset(stream, 0, len);
                return;
            }
            is->audio_buf_size = (unsigned int)audio_size;
            is->audio_buf_index = 0;
        }

        int copy_size = (int)(is->audio_buf_size - is->audio_buf_index);
        if (copy_size > len)
            copy_size = len;

        memcpy(stream, is->audio_buf + is->audio_buf_index, copy_size);
        stream += copy_size;
        len -= copy_size;
        is->audio_buf_index += (unsigned int)copy_size;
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
        if (!is->texture)
        {
            LOGD("player", "SDL_CreateTexture failed: %s", SDL_GetError());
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
        SDL_LockMutex(is->pictq.mutex);
        int pictq_size = is->pictq.size;
        SDL_UnlockMutex(is->pictq.mutex);

        if (pictq_size == 0)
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
        if (SDL_AtomicGet(&is->quit))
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
    if (!is || !is->av_format_context)
        return AVERROR(EINVAL);

    AVFormatContext *ic = is->av_format_context;
    if (stream_index < 0 || stream_index >= (int)ic->nb_streams)
        return AVERROR(EINVAL);

    AVStream *st = ic->streams[stream_index];
    const AVCodec *codec = avcodec_find_decoder(st->codecpar->codec_id);
    if (!codec) {
        LOGD("player", "decoder not found for stream %d", stream_index);
        return AVERROR_DECODER_NOT_FOUND;
    }

    AVCodecContext *avctx = avcodec_alloc_context3(codec);
    if (!avctx)
        return AVERROR(ENOMEM);

    int ret = avcodec_parameters_to_context(avctx, st->codecpar);
    if (ret < 0)
        goto fail;

    avctx->pkt_timebase = st->time_base;
    ret = avcodec_open2(avctx, codec, nullptr);
    if (ret < 0)
        goto fail;

    switch (avctx->codec_type) {
    case AVMEDIA_TYPE_AUDIO: {
        int channels = avctx->channels;
        if (channels <= 0) {
            ret = AVERROR_INVALIDDATA;
            goto fail;
        }
        uint64_t channel_layout = avctx->channel_layout;
        if (!channel_layout)
            channel_layout = av_get_default_channel_layout(channels);

        ret = audio_open(is, channel_layout, channels, avctx->sample_rate);
        if (ret < 0)
            goto fail;

        is->audio_ctx = avctx;
        is->audio_st = st;
        is->audio_index = stream_index;
        is->audio_buf_size = 0;
        is->audio_buf_index = 0;
        SDL_PauseAudio(0);
        break;
    }
    case AVMEDIA_TYPE_VIDEO:
        is->video_ctx = avctx;
        is->video_st = st;
        is->video_index = stream_index;
        is->frame_timer = (double)av_gettime() / 1000000.0;
        is->frame_last_delay = 40e-3;
        is->video_current_pts_time = av_gettime();
        is->decodec_tid = SDL_CreateThread(decode_thread, "decode_thread", is);
        if (!is->decodec_tid) {
            ret = AVERROR(ENOMEM);
            is->video_ctx = nullptr;
            is->video_st = nullptr;
            is->video_index = -1;
            goto fail;
        }
        break;
    default:
        ret = AVERROR_DECODER_NOT_FOUND;
        goto fail;
    }

    return 0;

fail:
    avcodec_free_context(&avctx);
    return ret;
}

int read_thread(void *arg)
{
    int ret = 0;
    int video_index = -1;
    int audio_index = -1;
    VideoState *is = (VideoState *)arg;
    AVFormatContext *ic = nullptr;
    AVPacket *pkt = av_packet_alloc();
    if (!pkt)
        return AVERROR(ENOMEM);

    ret = avformat_open_input(&ic, is->file_name, nullptr, nullptr);
    if (ret < 0) {
        char errbuf[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_strerror(ret, errbuf, sizeof(errbuf));
        LOGD("player", "avformat_open_input failed: %s", errbuf);
        goto end;
    }
    is->av_format_context = ic;

    ret = avformat_find_stream_info(ic, nullptr);
    if (ret < 0) {
        LOGD("player", "avformat_find_stream_info failed: %d", ret);
        goto end;
    }

    for (unsigned int i = 0; i < ic->nb_streams; ++i) {
        AVMediaType type = ic->streams[i]->codecpar->codec_type;
        if (type == AVMEDIA_TYPE_VIDEO && video_index < 0)
            video_index = (int)i;
        else if (type == AVMEDIA_TYPE_AUDIO && audio_index < 0)
            audio_index = (int)i;
    }

    if (video_index < 0 && audio_index < 0) {
        ret = AVERROR_STREAM_NOT_FOUND;
        goto end;
    }

    if (audio_index >= 0) {
        ret = stream_component_open(is, audio_index);
        if (ret < 0) {
            LOGD("player", "open audio stream failed: %d", ret);
            goto end;
        }
    }

    if (video_index >= 0) {
        AVStream *st = ic->streams[video_index];
        AVRational sar = av_guess_sample_aspect_ratio(ic, st, nullptr);
        if (st->codecpar->width > 0 && st->codecpar->height > 0)
            set_default_window_size(st->codecpar->width, st->codecpar->height, sar);

        ret = stream_component_open(is, video_index);
        if (ret < 0) {
            LOGD("player", "open video stream failed: %d", ret);
            goto end;
        }
    }

    while (!SDL_AtomicGet(&is->quit)) {
        // 读取队列大小时必须持有各自的 mutex。
        int audio_bytes = 0, video_bytes = 0;
        SDL_LockMutex(is->audioq.mutex);
        audio_bytes = is->audioq.size;
        SDL_UnlockMutex(is->audioq.mutex);
        SDL_LockMutex(is->videoq.mutex);
        video_bytes = is->videoq.size;
        SDL_UnlockMutex(is->videoq.mutex);

        if (audio_bytes > MAX_QUEUE_SIZE || video_bytes > MAX_QUEUE_SIZE) {
            SDL_Delay(10);
            continue;
        }

        ret = av_read_frame(ic, pkt);
        if (ret == AVERROR_EOF) {
            ret = 0;
            break;
        }
        if (ret == AVERROR(EAGAIN)) {
            SDL_Delay(10);
            continue;
        }
        if (ret < 0) {
            char errbuf[AV_ERROR_MAX_STRING_SIZE] = {0};
            av_strerror(ret, errbuf, sizeof(errbuf));
            LOGD("player", "av_read_frame failed: %s", errbuf);
            break;
        }

        if (pkt->stream_index == is->video_index)
            ret = packet_queue_put(&is->videoq, pkt);
        else if (pkt->stream_index == is->audio_index)
            ret = packet_queue_put(&is->audioq, pkt);
        else {
            av_packet_unref(pkt);
            ret = 0;
        }

        if (ret < 0) {
            LOGD("player", "packet_queue_put failed: %d", ret);
            break;
        }
    }

    // 当前版本先保留读线程等待退出的模型；解码器 EOF flush 需要单独完善。
    while (!SDL_AtomicGet(&is->quit))
        SDL_Delay(50);

end:
    av_packet_free(&pkt);
    if (ret < 0) {
        SDL_Event event;
        SDL_zero(event);
        event.type = FF_QUIT_EVENT;
        event.user.data1 = is;
        SDL_PushEvent(&event);
    }
    return ret;
}

static void stream_component_close(VideoState *is, int stream_index)
{
    if (!is || !is->av_format_context ||
        stream_index < 0 || stream_index >= (int)is->av_format_context->nb_streams)
        return;

    AVMediaType type = is->av_format_context->streams[stream_index]->codecpar->codec_type;
    switch (type) {
    case AVMEDIA_TYPE_AUDIO:
        SDL_CloseAudio();
        swr_free(&is->audio_swr_ctx);
        av_freep(&is->audio_buf);
        is->audio_buf_size = is->audio_buf_index = 0;
        av_frame_free(&is->audio_frame);
        avcodec_free_context(&is->audio_ctx);
        is->audio_st = nullptr;
        is->audio_index = -1;
        break;
    case AVMEDIA_TYPE_VIDEO:
        frame_queue_abort(&is->pictq);
        SDL_WaitThread(is->decodec_tid, nullptr);
        is->decodec_tid = nullptr;
        avcodec_free_context(&is->video_ctx);
        is->video_st = nullptr;
        is->video_index = -1;
        break;
    default:
        break;
    }
}

static void stream_close(VideoState *is)
{
    if (!is) return;

    SDL_AtomicSet(&is->quit, 1);

    if (is->audioq.mutex) {
        SDL_LockMutex(is->audioq.mutex);
        if (is->audioq.cond) SDL_CondBroadcast(is->audioq.cond);
        SDL_UnlockMutex(is->audioq.mutex);
    }
    if (is->videoq.mutex) {
        SDL_LockMutex(is->videoq.mutex);
        if (is->videoq.cond) SDL_CondBroadcast(is->videoq.cond);
        SDL_UnlockMutex(is->videoq.mutex);
    }

    if (is->read_tid) {
        SDL_WaitThread(is->read_tid, nullptr);
        is->read_tid = nullptr;
    }

    if (is->audio_index >= 0)
        stream_component_close(is, is->audio_index);
    if (is->video_index >= 0)
        stream_component_close(is, is->video_index);

    av_frame_free(&is->audio_frame);
    avcodec_free_context(&is->audio_ctx);
    avcodec_free_context(&is->video_ctx);
    avformat_close_input(&is->av_format_context);

    packet_queue_destroy(&is->videoq);
    packet_queue_destroy(&is->audioq);
    frame_queue_destory(&is->pictq);

    av_freep(&is->file_name);
    if (is->texture)
        SDL_DestroyTexture(is->texture);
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
    av_init_packet(&is->audio_pkt);
    is->audio_pkt.data = nullptr;
    is->audio_pkt.size = 0;
    av_init_packet(&is->video_pkt);
    is->video_pkt.data = nullptr;
    is->video_pkt.size = 0;
    is->audio_frame = av_frame_alloc();
    if (!is->audio_frame) {
        av_free(is);
        return nullptr;
    }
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
            do_exit((VideoState *)event.user.data1);
            return;
        case SDL_QUIT:
            SDL_AtomicSet(&is->quit, 1);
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