#include <iostream>
#include <string>
#include <pthread.h> // g_main_loop のため

// GStreamer
#include <gst/gst.h>
#include <gst/app/gstappsink.h>

// Jetson (NvBufSurface)
// DeepStream SDK がある場合:
#include <nvbufsurface.h>

// OpenCV
#include <opencv2/opencv.hpp>
#include <opencv2/core/cuda.hpp>
#include <opencv2/cudaarithm.hpp> // cv::cuda::* 処理の例として

// メインループ用のデータ構造
typedef struct {
    GMainLoop *loop;
    GstElement *pipeline;
} AppData;


/**
 * @brief GStreamerのappsinkからバッファを受け取るコールバック関数
 */
static GstFlowReturn on_new_sample(GstAppSink *appsink, gpointer user_data) {
    GstSample *sample = gst_app_sink_pull_sample(appsink);
    if (!sample) {
        g_printerr("Failed to pull sample\n");
        return GST_FLOW_ERROR;
    }

    GstBuffer *buffer = gst_sample_get_buffer(sample);
    if (!buffer) {
        g_printerr("Failed to get buffer from sample\n");
        gst_sample_unref(sample);
        return GST_FLOW_ERROR;
    }

    GstMapInfo map;
    if (gst_buffer_map(buffer, &map, GST_MAP_READ)) {
        
        // GStreamerバッファのデータをNvBufSurfaceとしてキャスト
        NvBufSurface *surf = (NvBufSurface *)map.data;

        // バッチ処理されている可能性があるため、最初のサーフェス(index 0)を取得
        if (surf->numFilled > 0) {
            NvBufSurfaceParams *surfParams = &surf->surfaceList[0];

            // GPUポインタとサーフェスの詳細を取得
            void *cuda_ptr = surfParams->dataPtr;
            int width = surfParams->width;
            int height = surfParams->height;
            int pitch = surfParams->pitch;      // 1行あたりのバイト数 (Stride)
            
            // パイプラインで 'BGRx' を指定したので、CV_8UC4 (8bit, 4チャンネル)
            int cv_type = CV_8UC4; 

            // --- ゼロコピーでのGpuMatラッパー作成 ---
            // このGpuMatはデータを所有しない (cudaFreeを呼ばない)
            // このGpuMatは、gst_buffer_unmap が呼ばれるまでしか有効でない！
            cv::cuda::GpuMat gpu_mat_wrapper(height, width, cv_type, cuda_ptr, pitch);

            // --- ここでGPUを使ったOpenCV処理を実行する ---
            
            // 例1: サイズを出力
            // (この処理は高速なので、バッファがアンマップされる前に余裕で終わる)
            std::cout << "Frame Received: GpuMat Size = " 
                      << gpu_mat_wrapper.cols << "x" << gpu_mat_wrapper.rows 
                      << ", Pitch=" << pitch << std::endl;

            cv::Mat cpu_mat;
            gpu_mat_wrapper.download(cpu_mat);

            cv::imshow("OpenCV Window", cpu_mat);
            cv::waitKey(10);

            // 例2: データを unmap 後も使いたい場合 (必須)
            // .clone() することで、GPU内で新しいメモリ領域にデータがコピーされる
            // cv::cuda::GpuMat my_own_gpu_mat = gpu_mat_wrapper.clone();

            // --- 処理完了 ---
        }
        
        // 【重要】必ずバッファをアンマップする
        gst_buffer_unmap(buffer, &map);

    } // gst_buffer_map

    gst_sample_unref(sample);
    return GST_FLOW_OK;
}


int main(int argc, char *argv[]) {
    gst_init(&argc, &argv);

    AppData data;
    data.loop = g_main_loop_new(NULL, FALSE);

    // GStreamerパイプラインの定義
    // nvarguscamerasrc (CSIカメラ) からNVMMメモリで映像を受け取り、
    // nvvidconv で色空間を BGRx (OpenCVが扱いやすい4ch) に変換し、
    // appsink (mysink) にNVMMメモリのまま渡す
    const gchar *pipeline_str = 
        "nvarguscamerasrc sensor-id=0 ! "
        "video/x-raw(memory:NVMM), width=(int)1920, height=(int)1080, format=(string)NV12, framerate=(fraction)30/1 ! "
        "nvvidconv ! "
        "video/x-raw(memory:NVMM), format=(string)BGRx ! "
        "appsink name=mysink drop=true sync=false";

    GError *error = NULL;
    data.pipeline = gst_parse_launch(pipeline_str, &error);

    if (error) {
        g_printerr("Failed to parse pipeline: %s\n", error->message);
        g_error_free(error);
        return -1;
    }

    // appsink要素を取得
    GstElement *appsink = gst_bin_get_by_name(GST_BIN(data.pipeline), "mysink");
    
    // appsinkの設定: コールバック関数を登録
    g_object_set(G_OBJECT(appsink), "emit-signals", TRUE, NULL);
    g_signal_connect(G_OBJECT(appsink), "new-sample", G_CALLBACK(on_new_sample), NULL);

    // パイプラインを再生状態にする
    gst_element_set_state(data.pipeline, GST_STATE_PLAYING);
    g_print("Pipeline is running (Ctrl+C to stop)...\n");

    // メインループを開始 (Ctrl+Cが押されるまで待機)
    g_main_loop_run(data.loop);

    // 終了処理
    g_print("Stopping pipeline...\n");
    gst_element_set_state(data.pipeline, GST_STATE_NULL);
    gst_object_unref(data.pipeline);
    g_main_loop_unref(data.loop);

    return 0;
}