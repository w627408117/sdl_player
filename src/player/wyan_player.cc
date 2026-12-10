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

    int quie;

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
        }

        if (!is->audio_swr_ctx)
        {
            uint64_t in_ch_layout = is->audio_ctx->channel_layout;
            uint64_t out_ch_layout = in_ch_layout;

            if (is->audio_ctx->sample_fmt != AV_SAMPLE_FMT_S16)
            {
            }
        }
    }

_OUT:
    return ret;
}

int WyanPlayer::play(const std::string &file_path)
{
}