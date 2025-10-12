#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include "nvtestfilter.h"

#include <opencv2/core/cuda.hpp>
#include <opencv2/cudaimgproc.hpp>
#include "nvbufsurface.h"
#include <cuda_runtime.h>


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
    GST_STATIC_CAPS("video/x-raw(memory:NVMM),format=(string)BGRx")
);

static GstStaticPadTemplate src_template = GST_STATIC_PAD_TEMPLATE(
    "src",
    GST_PAD_SRC,
    GST_PAD_ALWAYS,
    GST_STATIC_CAPS("video/x-raw(memory:NVMM),format=(string)GRAY8")
);

// Forward declarations of static functions
static void gst_nv_test_filter_class_init(GstNvTestFilterClass *klass);
static void gst_nv_test_filter_init(GstNvTestFilter *filter);
static gboolean gst_nv_test_filter_set_caps(GstBaseTransform *base, GstCaps *incaps, GstCaps *outcaps);
static GstFlowReturn gst_nv_test_filter_transform(
    GstBaseTransform *base, GstBuffer *inbuf, GstBuffer *outbuf);
static gboolean gst_nv_test_filter_transform_size(
    GstBaseTransform *base, GstPadDirection direction, GstCaps *caps,
    gsize size, GstCaps *othercaps, gsize *othersize);
static GstCaps* gst_nv_test_filter_transform_caps(GstBaseTransform * base,
    GstPadDirection direction, GstCaps * caps, GstCaps * filter);


static void gst_nv_test_filter_class_init(GstNvTestFilterClass *klass) {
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
    base_transform_class->transform = GST_DEBUG_FUNCPTR(gst_nv_test_filter_transform);
    base_transform_class->transform_size = GST_DEBUG_FUNCPTR(gst_nv_test_filter_transform_size);
    base_transform_class->transform_caps = GST_DEBUG_FUNCPTR(gst_nv_test_filter_transform_caps);
}

static void gst_nv_test_filter_init(GstNvTestFilter *filter) {
    gst_video_info_init(&filter->video_info);
}

static gboolean gst_nv_test_filter_set_caps(GstBaseTransform *base, GstCaps *incaps, GstCaps *outcaps) {
    GstNvTestFilter *filter = GST_NV_TEST_FILTER(base);
    if (!gst_video_info_from_caps(&filter->video_info, incaps)) {
        GST_ERROR_OBJECT(filter, "Failed to parse input caps");
        return FALSE;
    }
    return TRUE;
}

static gboolean gst_nv_test_filter_transform_size(GstBaseTransform *base, GstPadDirection direction,
    GstCaps *caps, gsize size, GstCaps *othercaps, gsize *othersize) {
    GstVideoInfo info;

    // サイズを計算したい先の Caps ('othercaps') をパースする
    if (!gst_video_info_from_caps(&info, othercaps)) {
        GST_WARNING_OBJECT(base, "Failed to parse othercaps");
        return FALSE;
    }

    // othercaps のフォーマットに基づいてサイズを計算する
    switch (GST_VIDEO_INFO_FORMAT(&info)) {
        case GST_VIDEO_FORMAT_GRAY8:
            *othersize = (gsize)info.width * info.height;
            break;
        case GST_VIDEO_FORMAT_BGRx:
            *othersize = (gsize)info.width * info.height * 4;
            break;
        default:
            // サポートしていないフォーマットの場合は失敗させる
            return FALSE;
    }

    return TRUE;
}

static GstFlowReturn gst_nv_test_filter_transform(GstBaseTransform *base, GstBuffer *inbuf, GstBuffer *outbuf) {
    GstNvTestFilter *filter = GST_NV_TEST_FILTER(base);
    GstMapInfo in_map_info, out_map_info;
    NvBufSurface *in_surface = NULL, *out_surface = NULL;
    cudaError_t cuda_err;

    // 入力バッファと出力バッファを両方マッピング
    if (!gst_buffer_map(inbuf, &in_map_info, GST_MAP_READ) || !gst_buffer_map(outbuf, &out_map_info, GST_MAP_WRITE)) {
        GST_ERROR_OBJECT(filter, "Failed to map GstBuffers");
        return GST_FLOW_ERROR;
    }

    in_surface = (NvBufSurface *)in_map_info.data;
    out_surface = (NvBufSurface *)out_map_info.data;

    try {
        if (!in_surface || !out_surface) {
            GST_ERROR_OBJECT(filter, "NvBufSurface not found in GstBuffer");
            throw std::runtime_error("NvBufSurface not found");
        }

        // 入力 (BGRx) の GpuMat を作成
        cv::cuda::GpuMat src_gpu(
            GST_VIDEO_INFO_HEIGHT(&filter->video_info),
            GST_VIDEO_INFO_WIDTH(&filter->video_info),
            CV_8UC4,
            in_surface->surfaceList[0].dataPtr,
            in_surface->surfaceList[0].planeParams.pitch[0]
        );

        // 出力 (GRAY8) の GpuMat を作成
        cv::cuda::GpuMat dst_gpu(
            GST_VIDEO_INFO_HEIGHT(&filter->video_info),
            GST_VIDEO_INFO_WIDTH(&filter->video_info),
            CV_8UC1, // GRAY8 は 1 チャンネル
            out_surface->surfaceList[0].dataPtr,
            out_surface->surfaceList[0].planeParams.pitch[0]
        );

        // BGRx から GRAY8 へ変換
        cv::cuda::cvtColor(src_gpu, dst_gpu, cv::COLOR_BGRA2GRAY);

        cuda_err = cudaStreamSynchronize(0); // デフォルトストリームを同期
        if (cuda_err != cudaSuccess) {
            GST_ERROR_OBJECT(filter, "CUDA stream sync failed: %s", cudaGetErrorString(cuda_err));
        }
    } catch (const cv::Exception& ex) {
        GST_ERROR_OBJECT(filter, "OpenCV exception: %s", ex.what());
    }
    catch (const std::exception& ex) {
        GST_ERROR_OBJECT(filter, "Standard exception: %s", ex.what());
    } catch (...) {
        GST_ERROR_OBJECT(filter, "Unknown exception occurred");
    }

    // マッピング解除
    gst_buffer_unmap(inbuf, &in_map_info);
    gst_buffer_unmap(outbuf, &out_map_info);

    return GST_FLOW_OK;
}

static GstCaps* gst_nv_test_filter_transform_caps(GstBaseTransform * base,
    GstPadDirection direction, GstCaps * caps, GstCaps * filter)
{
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

    return ret;
}

// --- プラグイン定義 (変更なし) ---
gboolean plugin_init(GstPlugin *plugin) {
    GST_DEBUG_CATEGORY_INIT(gst_nv_test_filter_debug, "nvtestfilter", 0, "NvTestFilter Plugin");
    return gst_element_register(plugin, "nvtestfilter", GST_RANK_NONE, GST_TYPE_NV_TEST_FILTER);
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