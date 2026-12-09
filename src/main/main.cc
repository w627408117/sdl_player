#include "player/wyan_player.h"
#include "log/log.h"
#include <stdint.h>
#include <SDL2/SDL.h>
#include "player/profiler/media_profiler.h"
#include "player/demuxer/demuxer.h"
#include <libavformat/avformat.h>
#include "player/remux/remux.h"
#include "player/cut/cut_media.h"
#include "player/encode/encode_video.h"
#include "player/encode/encode_audio.h"

int main()
{
    wyan::log::Log log("../local_log/log.txt");
    // wyan::player::WyanPlayer wyan_player;
    // wyan_player.init();

    // int open_status = wyan_player.openMediaFile("../media_test_20s.mp4");
    // if (open_status < 0)
    // {
    //     char err_buf[AV_ERROR_MAX_STRING_SIZE] = {0};
    //     av_strerror(open_status, err_buf, sizeof(err_buf));
    //     LOGE("player", "avformat_open_input failed: %s (error_code: %d)", err_buf, open_status);
    //     return -1;
    // }

    // wyan_player.profileMediaFile();
    // // wyan_player.findVideoStreamInfo();
    // // wyan_player.openVideoCodec();
    // // wyan_player.decodeVideo();

    // wyan_player.findAudioStreamInfo();
    // wyan_player.openAudioCodec();
    // wyan_player.init_sdl_audio();
    // wyan_player.decodeAudio();

    // wyan::profiler::MediaProfiler media_profiler;
    // media_profiler.load_media_file("../media_test_20s.mp4");
    // media_profiler.profile_media();

    // wyan::demuxer::Demuxer dexmuxer("../media_test_20s.mp4");
    // dexmuxer.extract_video();
    // dexmuxer.extract_audio();

    // int ret = avpriv_io_delete("../local_log/log.txt");
    // char err_buf[AV_ERROR_MAX_STRING_SIZE] = {0};
    // av_strerror(ret, err_buf, sizeof(err_buf));
    // std::cout << "error : " << err_buf << std::endl;

    // wyan::remux::Remux remux;
    // remux.remux("../media_test_20s.mp4", "../local_log/output.mov");

    // wyan::cut::CutMedia cut_media;
    // cut_media.cut_media("../media_test_20s.mp4", "../local_log/output.mov", 2, 10);

    // wyan::encode::EncodeVideo encode_video;
    // encode_video.encode_video("../local_log/output.h264", "libx264");

    wyan::audio::EncodeAudio encodec_audio;
    encodec_audio.encode_audio("../local_log/output.aac", "aac");
    
    return EXIT_SUCCESS;
}