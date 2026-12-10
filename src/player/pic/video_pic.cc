#include "player/pic/video_pic.h"

using namespace wyan::video_pic;

void saveBMP(struct SwsContext *img_convert_ctx, AVFrame *frame, int w, int h, char *filename)
{
    //1 先进行转换,  YUV420=>RGB24:
    // int w = img_convert_ctx->frame_dst->width;
    // int h = img_convert_ctx->frame_dst->height;

    int data_size = w * h * 3;

    AVFrame *pFrameRGB = av_frame_alloc();
  
    //avpicture_fill((AVPicture *)pFrameRGB, buffer, AV_PIX_FMT_BGR24, w, h);
    pFrameRGB->width = w;
    pFrameRGB->height = h;
    pFrameRGB->format =  AV_PIX_FMT_BGR24;

    av_frame_get_buffer(pFrameRGB, 0);

    sws_scale(img_convert_ctx, 
	          (const uint8_t* const *)frame->data, 
              frame->linesize,
              0, frame->height, pFrameRGB->data, pFrameRGB->linesize);

    //2 构造 BITMAPINFOHEADER
    BITMAPINFOHEADER header;
    header.biSize = sizeof(BITMAPINFOHEADER);


    header.biWidth = w;
    header.biHeight = h*(-1);
    header.biBitCount = 24;
    header.biCompression = 0;
    header.biSizeImage = 0;
    header.biClrImportant = 0;
    header.biClrUsed = 0;
    header.biXPelsPerMeter = 0;
    header.biYPelsPerMeter = 0;
    header.biPlanes = 1;

    //3 构造文件头
    BITMAPFILEHEADER bmpFileHeader = {0,};
    //HANDLE hFile = NULL;
    DWORD dwTotalWriten = 0;
    DWORD dwWriten;

    bmpFileHeader.bfType = 0x4d42; //'BM';
    bmpFileHeader.bfSize = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER)+ data_size;
    bmpFileHeader.bfOffBits=sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER);

    FILE* pf = fopen(filename, "wb");
    fwrite(&bmpFileHeader, sizeof(BITMAPFILEHEADER), 1, pf);
    fwrite(&header, sizeof(BITMAPINFOHEADER), 1, pf);
    fwrite(pFrameRGB->data[0], 1, data_size, pf);
    fclose(pf);


    //释放资源
    //av_free(buffer);
    av_freep(&pFrameRGB[0]);
    av_free(pFrameRGB);
}

static void pgm_save(unsigned char *buf, int wrap, int xsize, int ysize,
                     char *filename)
{
    FILE *f;
    int i;

    f = fopen(filename, "w");
    fprintf(f, "P5\n%d %d\n%d\n", xsize, ysize, 255);
    for (i = 0; i < ysize; i++)
        fwrite(buf + i * wrap, 1, xsize, f);
    fclose(f);
}

static int decode_write_frame(const char *outfilename, AVCodecContext *avctx,
                              struct SwsContext *img_convert_ctx, AVFrame *frame, AVPacket *pkt)
{
    int ret = -1;
    char buf[1024];

    ret = avcodec_send_packet(avctx, pkt);
    if (ret < 0)
    {
        char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        LOGD("player", "Error while decoding frame, %s(%d)", av_strerror(ret, buffer, sizeof(buffer)), ret);
        return ret;
    }

    while (ret >= 0)
    {
        fflush(stdout);

        ret = avcodec_receive_frame(avctx, frame);
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF)
        {
            return 0;
        }
        else if (ret < 0)
        {
            return -1;
        }

        /* the picture is allocated by the decoder, no need to free it */
        snprintf(buf, sizeof(buf), "%s-%d.bmp", outfilename, avctx->frame_number);
        /*pgm_save(frame->data[0], frame->linesize[0],
                 frame->width, frame->height, buf);*/

        saveBMP(img_convert_ctx, frame, 160, 120, buf);
    }
    return 0;
}

int VideoPic::save_picture(const std::string &src_media_file, const std::string &out_file)
{
    int ret = 0;
    int ret_status = 0;
    int video_index = -1;

    av_log_set_level(AV_LOG_DEBUG);
    AVFormatContext *av_format_context = nullptr;
    AVCodec *codec = nullptr;

    AVStream *in_stream = nullptr;
    AVFrame *frame = nullptr;

    AVPacket packet;

    SwsContext *img_convert_ctx = nullptr;

    AVCodecContext *av_codec_context;

    ret = avformat_open_input(&av_format_context, src_media_file.c_str(), nullptr, nullptr);
    if (ret < 0)
    {
        char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        LOGD("save_picture", "av format open input error msg: %s", buffer);
        ret_status = -1;
        goto _CLEAR_RES;
    }

    ret = avformat_find_stream_info(av_format_context, nullptr);
    if (ret < 0)
    {
        char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        LOGD("save_picture", "avformat_find_stream_info error msg: %s", buffer);
        ret_status = -1;
        goto _CLEAR_RES;
    }

    video_index = av_find_best_stream(av_format_context, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    in_stream = av_format_context->streams[video_index];

    codec = avcodec_find_decoder(in_stream->codecpar->codec_id);
    if (codec == nullptr)
    {
        LOGD("save_picture", "avcodec_find_decoder error");
        ret_status = -1;
        goto _CLEAR_RES;
    }

    av_codec_context = avcodec_alloc_context3(nullptr);
    if (av_codec_context != nullptr)
    {
        LOGD("save_picture", "av_codec_context null");
        ret_status = -1;
        goto _CLEAR_RES;
    }

    ret = avcodec_parameters_to_context(av_codec_context, in_stream->codecpar);
    if (ret < 0)
    {
        char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        LOGD("save_picture", "avcodec_parameters_to_context error msg: %s", buffer);
        ret_status = -1;
        goto _CLEAR_RES;
    }

    ret = avcodec_open2(av_codec_context, codec, nullptr);
    if (ret < 0)
    {
        char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
        LOGD("save_picture", "avcodec_open2 error msg: %s", buffer);
        ret_status = -1;
        goto _CLEAR_RES;
    }

    img_convert_ctx = sws_getContext(av_codec_context->width, av_codec_context->height,
                                     av_codec_context->pix_fmt,
                                     160, 120,
                                     AV_PIX_FMT_BGR24,
                                     SWS_BICUBIC, NULL, NULL, NULL);

    if (img_convert_ctx == nullptr)
    {
        LOGD("save_picture", "sws_getContext error");
        ret_status = -1;
        goto _CLEAR_RES;
    }

    frame = av_frame_alloc();
    if (frame == nullptr)
    {
        LOGD("save_picture", "av_frame_alloc error");
        ret_status = -1;
        goto _CLEAR_RES;
    }

    while (av_read_frame(av_format_context, &packet) >= 0)
    {
        if (packet.stream_index == video_index)
        {
            if (decode_write_frame(out_file.c_str(), av_codec_context, img_convert_ctx, frame, &packet) < 0)
                exit(1);
        }

        av_packet_unref(&packet);
    }

    decode_write_frame(out_file.c_str(), av_codec_context, img_convert_ctx, frame, NULL);

_CLEAR_RES:
    avformat_close_input(&av_format_context);
    sws_freeContext(img_convert_ctx);
    avcodec_free_context(&av_codec_context);
    av_frame_free(&frame);
    return ret_status;
}