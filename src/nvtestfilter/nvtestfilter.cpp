#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "nvtestfilter.h"

#include <iostream>
#include <stdexcept>
#include <opencv2/core/cuda.hpp>
#include <opencv2/cudaimgproc.hpp>
#include "nvbufsurface.h"
#include <cuda_runtime.h>

// ★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★
// START: Manual GStreamer DMA-BUF definitions
// Jetson環境で gst-dma-buf.h が欠落している問題への対策として、
// 必要な構造体とマクロを直接定義します。
// GStreamerのライブラリ自体には実装が含まれているため、
// これによりコンパイルとリンクが可能になります。

// gst/video/video-info.h から
#ifndef GST_VIDEO_MAX_PLANES
#define GST_VIDEO_MAX_PLANES 4
#endif

// gst/dma-buf/gst-dma-buf.h から
typedef struct _GstDmaBufMeta GstDmaBufMeta;

struct _GstDmaBufMeta {
  GstMeta meta;
  gint fd[GST_VIDEO_MAX_PLANES];
};

// ★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★
// 修正：標準のDMA-BUF関数ではなく、NVIDIAのNVMMメモリ専用関数を宣言します。
// gst/gstnvv4l2allocator.h に由来しますが、ヘッダーがないため手動で定義します。
extern "C" gint gst_nvmm_memory_get_fd (GstMemory *mem);
// ★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★

// ★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★
// 修正：未定義シンボルエラーを回避するため、APIタイプを名前から直接取得します。
// これにより、特定の関数シンボルへの依存がなくなり、より堅牢になります。
#define GST_DMA_BUF_META_API_TYPE (g_type_from_name("GstDmaBufMetaAPI"))
#define gst_buffer_get_dma_buf_meta(b) \
  ((GstDmaBufMeta *)gst_buffer_get_meta((b), GST_DMA_BUF_META_API_TYPE))

// END: Manual GStreamer DMA-BUF definitions
// ★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★


GST_DEBUG_CATEGORY_STATIC(gst_nv_test_filter_debug);
#define GST_CAT_DEFAULT gst_nv_test_filter_debug

G_DEFINE_TYPE(
    GstNvTestFilter,
    gst_nv_test_filter,
    GST_TYPE_BASE_TRANSFORM)

static GstStaticPadTemplate sink_template = GST_STATIC_PAD_TEMPLATE(
    "sink",
    GST_PAD_SINK,
    GST_PAD_ALWAYS,
    GST_STATIC_CAPS(
        "video/x-raw(memory:NVMM), " \
        "format = (string)BGRx, " \
        "width = [16, 4096], " \
        "height = [16, 4096], " \
        "framerate = [0/1, 120/1]"
    )
);

static GstStaticPadTemplate src_template = GST_STATIC_PAD_TEMPLATE(
    "src",
    GST_PAD_SRC,
    GST_PAD_ALWAYS,
    GST_STATIC_CAPS(
        "video/x-raw(memory:NVMM), " \
        // 修正: 出力フォーマットをGRAY8に設定
        "format=(string)GRAY8, " \
        "width = [16, 4096], " \
        "height = [16, 4096], " \
        "framerate = [0/1, 120/1]"
    )
);


// Forward declarations of static functions
static void gst_nv_test_filter_class_init(GstNvTestFilterClass *klass);
static void gst_nv_test_filter_init(GstNvTestFilter *filter);
static gboolean gst_nv_test_filter_set_caps(GstBaseTransform *base, GstCaps *incaps, GstCaps *outcaps);
// ★★★ transform と transform_size のフォワード宣言を復活 ★★★
static GstFlowReturn gst_nv_test_filter_transform(
    GstBaseTransform *base, GstBuffer *inbuf, GstBuffer *outbuf);
static gboolean gst_nv_test_filter_transform_size(
    GstBaseTransform *base, GstPadDirection direction, GstCaps *caps,
    gsize size, GstCaps *othercaps, gsize *othersize);
// --- generate_output は不要になるので削除 ---
// static GstFlowReturn gst_nv_test_filter_generate_output(GstBaseTransform *base, GstBuffer **outbuf);
static GstCaps* gst_nv_test_filter_transform_caps(GstBaseTransform * base,
    GstPadDirection direction, GstCaps * caps, GstCaps * filter);


static void gst_nv_test_filter_class_init(GstNvTestFilterClass *klass) {
    printf("Init class NvTestFilter [start]\n");
    
    GstElementClass *element_class = GST_ELEMENT_CLASS(klass);
    GstBaseTransformClass *base_transform_class = GST_BASE_TRANSFORM_CLASS(klass);

    gst_element_class_set_static_metadata(
        element_class,
        "NvTestFilter",
        "Filter/Video",
        "Convert NVMM buffer from BGRx to GRAY8 using OpenCV CUDA",
        "DaiGuard <zenith.or.w@gmail.com>"
    );

    
    gst_element_class_add_static_pad_template(element_class, &sink_template);
    gst_element_class_add_static_pad_template(element_class, &src_template);

    base_transform_class->set_caps = GST_DEBUG_FUNCPTR(gst_nv_test_filter_set_caps);
    // ★★★ transform と transform_size を設定するように戻す ★★★
    base_transform_class->transform = GST_DEBUG_FUNCPTR(gst_nv_test_filter_transform);
    base_transform_class->transform_size = GST_DEBUG_FUNCPTR(gst_nv_test_filter_transform_size);
    base_transform_class->transform_caps = GST_DEBUG_FUNCPTR(gst_nv_test_filter_transform_caps);

    printf("Init class NvTestFilter [end]\n");
}

static void gst_nv_test_filter_init(GstNvTestFilter *filter) {
    printf("Init NvTestFilter [start]\n");
    gst_video_info_init(&filter->video_info);
    // --- out_video_info の初期化は不要 ---
    // gst_video_info_init(&filter->out_video_info);
    gst_base_transform_set_in_place(GST_BASE_TRANSFORM(filter), FALSE);
    printf("Init NvTestFilter [end]\n");
}

static gboolean gst_nv_test_filter_set_caps(GstBaseTransform *base, GstCaps *incaps, GstCaps *outcaps) {
    GST_INFO_OBJECT(base, "NvTestFilter Set caps [start]\n");

    GstNvTestFilter *filter = GST_NV_TEST_FILTER(base);
    if (!gst_video_info_from_caps(&filter->video_info, incaps)) {
        GST_ERROR_OBJECT(base, "Failed to parse input caps");
        return FALSE;
    }
    // --- outcaps のパースは不要 ---
    // if (!gst_video_info_from_caps(&filter->out_video_info, outcaps)) {
    //     GST_ERROR_OBJECT(base, "Failed to parse output caps");
    //     return FALSE;
    // }

    GST_INFO_OBJECT(base, "NvTestFilter Set caps [end]\n");

    return TRUE;
}

// ★★★ transform_size 関数を復活 ★★★
static gboolean gst_nv_test_filter_transform_size(
    GstBaseTransform *base, GstPadDirection direction, GstCaps *caps,
    gsize size, GstCaps *othercaps, gsize *othersize)
{
    GstVideoInfo info;
    if (!gst_video_info_from_caps(&info, othercaps)) {
        GST_WARNING_OBJECT(base, "Failed to parse caps for transform_size");
        return FALSE;
    }
    *othersize = GST_VIDEO_INFO_SIZE(&info);
    return TRUE;
}

// ★★★ transform 関数を復活させ、メタデータコピー処理を追加 ★★★
static GstFlowReturn gst_nv_test_filter_transform(
    GstBaseTransform *base, GstBuffer *inbuf, GstBuffer *outbuf)
{
    GstNvTestFilter *filter = GST_NV_TEST_FILTER(base);
    GstMapInfo in_map_info = GST_MAP_INFO_INIT;
    GstMapInfo out_map_info = GST_MAP_INFO_INIT;
    NvBufSurface *in_surface = NULL, *out_surface = NULL;
    cudaError_t cuda_err;
    GstFlowReturn ret = GST_FLOW_OK;

    GST_INFO_OBJECT(base, "NvTestFilter Transform [start]\n");

    if (!gst_buffer_map(inbuf, &in_map_info, GST_MAP_READ) || !gst_buffer_map(outbuf, &out_map_info, GST_MAP_WRITE)) {
        GST_ERROR_OBJECT(filter, "Failed to map GstBuffers");
        return GST_FLOW_ERROR;
    }

    in_surface = (NvBufSurface *)in_map_info.data;
    out_surface = (NvBufSurface *)out_map_info.data;

    // tryブロックの開始位置をFIXブロックの前に移動し、全体の処理を囲む
    try {
        // ★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★
        // FIX: The framework does not fully initialize the output NvBufSurface.
        // We must manually populate its metadata fields. The key is to get the
        // GPU device pointer from the buffer's DMA-BUF file descriptor.
        // ★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★
        if (in_surface && out_surface && in_surface->numFilled > 0)
        {
            // 1. Copy top-level metadata from the input surface.
            out_surface->gpuId = in_surface->gpuId;
            out_surface->batchSize = in_surface->batchSize;
            out_surface->numFilled = in_surface->numFilled;
            out_surface->memType = in_surface->memType;

            // 2. The surfaceList pointer is often NULL. Fix it by assuming the
            //    NvBufSurfaceParams array is allocated right after the NvBufSurface struct.
            if (!out_surface->surfaceList)
            {
                out_surface->surfaceList = (NvBufSurfaceParams *)(out_surface + 1);
            }

            // ★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★
            // 修正：標準関数からNVIDIA専用の gst_nvmm_memory_get_fd に変更します。
            // これにより、'gst_is_dmabuf_memory' assertion failed エラーを解決します。
            GstMemory *out_mem = gst_buffer_peek_memory(outbuf, 0);
            if (!out_mem) {
                throw std::runtime_error("Could not get GstMemory from output buffer.");
            }

            int dmabuf_fd = gst_nvmm_memory_get_fd(out_mem);
            if (dmabuf_fd < 0) {
                throw std::runtime_error("gst_nvmm_memory_get_fd failed. Is memory type NVMM?");
            }
            // ★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★

            // Use the NvBufSurface API to create a temporary surface from the FD.
            // This resolves the physical address to a mappable GPU device pointer.
            NvBufSurface *temp_surf_from_fd = nullptr;
            if (NvBufSurfaceFromFd(dmabuf_fd, (void**)(&temp_surf_from_fd)) != 0) {
                throw std::runtime_error("NvBufSurfaceFromFd failed.");
            }

            if (!temp_surf_from_fd || temp_surf_from_fd->numFilled == 0 || !temp_surf_from_fd->surfaceList[0].dataPtr) {
                NvBufSurfaceDestroy(temp_surf_from_fd);
                throw std::runtime_error("NvBufSurfaceFromFd succeeded but returned an invalid surface.");
            }

            // This is the GPU device pointer we need for OpenCV.
            void* gpu_pixel_data_start = temp_surf_from_fd->surfaceList[0].dataPtr;

            // 4. Now that we have the correct base GPU pointer, fill in the params for our out_surface.
            NvBufSurfaceParams *out_params = (NvBufSurfaceParams *)out_surface->surfaceList;
            gsize current_offset = 0;
            for (guint i = 0; i < out_surface->numFilled; i++)
            {
                // Copy resolution from the corresponding input surface.
                out_params[i].width = in_surface->surfaceList[i].width;
                out_params[i].height = in_surface->surfaceList[i].height;

                // Set properties for our known output format (GRAY8).
                out_params[i].colorFormat = NVBUF_COLOR_FORMAT_GRAY8;
                out_params[i].pitch = out_params[i].width; // For GRAY8, pitch equals width.
                out_params[i].layout = NVBUF_LAYOUT_PITCH;
                out_params[i].dataSize = out_params[i].pitch * out_params[i].height;

                // Set the data pointer using the resolved GPU base address and the current offset.
                out_params[i].dataPtr = (void *)((gchar *)gpu_pixel_data_start + current_offset);

                // Update offset for the next image in the batch.
                current_offset += out_params[i].dataSize;
            }

            // 5. We are done with the temporary surface.
            NvBufSurfaceDestroy(temp_surf_from_fd);
        }


        // ★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★
        // デバッグ情報を追加して、in_surface と out_surface の状態を確認します
        // ★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★
        GST_INFO_OBJECT(filter, "--- DUMPING SURFACES ---");
        if (in_surface) {
            GST_INFO_OBJECT(filter, "IN:  addr=%p, gpuId=%d, batchSize=%d, numFilled=%d, surfaceList=%p",
                (void*)in_surface, in_surface->gpuId, in_surface->batchSize, in_surface->numFilled, (void*)in_surface->surfaceList);
            if (in_surface->surfaceList) {
                GST_INFO_OBJECT(filter, "IN[0]: dataPtr=%p, width=%d, height=%d, pitch=%d",
                    in_surface->surfaceList[0].dataPtr, in_surface->surfaceList[0].width,
                    in_surface->surfaceList[0].height, in_surface->surfaceList[0].pitch);
            }
        } else {
            GST_INFO_OBJECT(filter, "IN:  surface is NULL");
        }

        if (out_surface) {
            GST_INFO_OBJECT(filter, "OUT: addr=%p, gpuId=%d, batchSize=%d, numFilled=%d, surfaceList=%p",
                (void*)out_surface, out_surface->gpuId, out_surface->batchSize, out_surface->numFilled, (void*)out_surface->surfaceList);
            if (out_surface->surfaceList) {
                // 注意: ここでクラッシュする場合、out_surface->surfaceList が不正なポインタである可能性があります
                GST_INFO_OBJECT(filter, "OUT[0]: dataPtr=%p, width=%d, height=%d, pitch=%d",
                    out_surface->surfaceList[0].dataPtr, out_surface->surfaceList[0].width,
                    out_surface->surfaceList[0].height, out_surface->surfaceList[0].pitch);
            }
        } else {
            GST_INFO_OBJECT(filter, "OUT: surface is NULL");
        }
        GST_INFO_OBJECT(filter, "--- END DUMP ---");


        // Set the CUDA device context to ensure all subsequent CUDA/OpenCV calls
        // are executed on the correct GPU. This is crucial in multi-threaded
        // environments like GStreamer.
        cudaError_t cuda_err_set_dev = cudaSetDevice(in_surface->gpuId);
        if (cuda_err_set_dev != cudaSuccess) {
            throw std::runtime_error("Failed to set CUDA device context: " + std::string(cudaGetErrorString(cuda_err_set_dev)));
        }

        if (!in_surface || in_surface->numFilled == 0) {
            throw std::runtime_error("Input NvBufSurface is not filled");
        }
        if (!out_surface) {
            throw std::runtime_error("Output NvBufSurface is null (allocated by framework)");
        }

        // ★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★
        // メタデータは上記のFIXブロックでコピーされるようになったため、この部分は不要です
        // ★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★★
        /*
        out_surface->gpuId = in_surface->gpuId;
        out_surface->batchSize = in_surface->batchSize;
        out_surface->numFilled = in_surface->numFilled; // これもコピーしておく
        */

        if (!in_surface->surfaceList || !in_surface->surfaceList[0].dataPtr) {
             throw std::runtime_error("Input NvBufSurface data pointer is null");
        }
        if (!out_surface->surfaceList || !out_surface->surfaceList[0].dataPtr) {
            throw std::runtime_error("Output NvBufSurface data pointer is null after fix-up");
        }

        cv::cuda::GpuMat src_gpu(
            in_surface->surfaceList[0].height,
            in_surface->surfaceList[0].width,
            CV_8UC4,
            in_surface->surfaceList[0].dataPtr,
            in_surface->surfaceList[0].pitch
        );

        cv::cuda::GpuMat dst_gpu(
            out_surface->surfaceList[0].height,
            out_surface->surfaceList[0].width,
            CV_8UC1,
            out_surface->surfaceList[0].dataPtr,
            out_surface->surfaceList[0].pitch
        );

        cv::cuda::cvtColor(src_gpu, dst_gpu, cv::COLOR_BGRA2GRAY);

        cuda_err = cudaStreamSynchronize(0);
        if (cuda_err != cudaSuccess) {
            throw std::runtime_error("CUDA stream sync failed: " + std::string(cudaGetErrorString(cuda_err)));
        }
    }
    catch (const std::exception& ex) {
        GST_ERROR_OBJECT(filter, "Exception caught in transform: %s", ex.what());
        ret = GST_FLOW_ERROR;
    }

    gst_buffer_unmap(inbuf, &in_map_info);
    gst_buffer_unmap(outbuf, &out_map_info);

    GST_INFO_OBJECT(base, "NvTestFilter Transform [end]\n");

    return ret;
}


// --- generate_output を削除 ---

static GstCaps* gst_nv_test_filter_transform_caps(GstBaseTransform * base,
    GstPadDirection direction, GstCaps * caps, GstCaps * filter)
{
    GST_INFO_OBJECT(base, "NvTestFilter Transform caps [start]\n");

    GstCaps *ret = gst_caps_copy(caps);
    GstStructure *s;
    guint i;

    GST_DEBUG_OBJECT(base, "Transforming caps in direction %s",
        (direction == GST_PAD_SINK) ? "sink->src" : "src->sink");
        
    for (i = 0; i < gst_caps_get_size(ret); i++) {
        s = gst_caps_get_structure(ret, i);

        // 問い合わせの方向をチェックする
        if (direction == GST_PAD_SINK) {
            // 方向: sink -> src (下流へ)
            // 入力(BGRx)から出力(GRAY8)を計算する
            gst_structure_set(s, "format", G_TYPE_STRING, "GRAY8", NULL);
        } else { // direction == GST_PAD_SRC
            // 方向: src -> sink (上流へ)
            // 出力(GRAY8)から入力(BGRx)を計算する
            gst_structure_set(s, "format", G_TYPE_STRING, "BGRx", NULL);
        }
    }

   GST_INFO_OBJECT(base, "NvTestFilter Transform caps [end]\n");

    return ret;
}

// --- プラグイン定義 (変更なし) ---
gboolean plugin_init(GstPlugin *plugin) {
    printf("Init plugin [start]\n");

    GST_DEBUG_CATEGORY_INIT(gst_nv_test_filter_debug, "nvtestfilter", 0, "NvTestFilter Plugin");
    gboolean ret = gst_element_register(plugin, "nvtestfilter", GST_RANK_NONE, GST_TYPE_NV_TEST_FILTER);

    printf("Init plugin [end]\n");
    return ret;
}

#ifndef VERSION
#define VERSION "0.1"
#endif
#ifndef PACKAGE
#define PACKAGE "nvtestfilter"
#endif
#ifndef PACKAGE_NAME
#define PACKAGE_NAME "NvTestFilter"
#endif
#ifndef PACKAGE_ORIGIN
#define PACKAGE_ORIGIN "https://example.com/"
#endif

GST_PLUGIN_DEFINE(
    GST_VERSION_MAJOR,
    GST_VERSION_MINOR,
    nvtestfilter,
    "A test filter plugin using OpenCV CUDA",
    plugin_init,
    VERSION,
    "LGPL",
    PACKAGE_NAME,
    PACKAGE_ORIGIN
)