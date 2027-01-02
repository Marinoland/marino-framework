package com.marinoland.framework

import android.os.Looper
import android.util.Log
import com.google.android.libraries.ads.mobile.sdk.MobileAds
import com.google.android.libraries.ads.mobile.sdk.banner.AdSize
import com.google.android.libraries.ads.mobile.sdk.banner.AdView
import com.google.android.libraries.ads.mobile.sdk.banner.BannerAd
import com.google.android.libraries.ads.mobile.sdk.banner.BannerAdRequest
import com.google.android.libraries.ads.mobile.sdk.common.AdLoadCallback
import com.google.android.libraries.ads.mobile.sdk.common.LoadAdError
import com.google.android.libraries.ads.mobile.sdk.initialization.InitializationConfig
import org.mozilla.javascript.Undefined

class AdsApi(private val activity: MainActivity) : AdsSession {
    private var adView: AdView? = null
    private var unitName = ""
    private var anchor = "bottom"
    private var loadedWidthDp = -1
    private var loadedHeightDp = -1
    private var requestId = 0
    @Volatile private var started = false
    @Volatile private var closed = false

    override fun close() {
        closed = true
        fun finish() {
            val view = adView ?: return
            adView = null
            activity.removeBanner()
            view.destroy()
        }
        if (Looper.myLooper() == Looper.getMainLooper()) finish()
        else activity.runOnUiThread { finish() }
    }

    override fun onConfigurationChanged() {
        if (!started || closed) return
        fun refresh() {
            if (closed || activity.isDestroyed) return
            val view = adView
            if (view == null) {
                activity.arrangeBanner()
                return
            }
            val size = currentSize()
            val sizeChanged = size.width != loadedWidthDp || size.height != loadedHeightDp
            if (sizeChanged) {
                loadedWidthDp = size.width
                loadedHeightDp = size.height
                view.resize(size)
            }
            activity.arrangeBanner()
            if (sizeChanged) requestAd(view, size)
        }
        if (Looper.myLooper() == Looper.getMainLooper()) refresh()
        else activity.runOnUiThread { refresh() }
    }

    fun banner() {
        showBanner("bottom")
    }

    fun banner(position: Any?) {
        showBanner(bannerPlace(position))
    }

    private fun showBanner(position: String) {
        if (started) throw IllegalStateException("A banner is already shown.")
        val androidAds = activity.adsConfiguration?.optJSONObject("android")
        val appId = androidAds?.optString("appId")?.trim().orEmpty()
        val unit = androidAds?.optString("banner")?.trim().orEmpty()
        if (appId.isEmpty() || unit.isEmpty()) {
            throw IllegalArgumentException(
                "ads.android.appId and ads.android.banner are required."
            )
        }
        started = true
        anchor = position
        unitName = unit
        Thread {
            try {
                MobileAds.initialize(
                    activity,
                    InitializationConfig.Builder(appId).build()
                ) { }
                activity.runOnUiThread { load() }
            } catch (exception: Exception) {
                Log.w("Marino Framework", "Banner ad failed to start: ${exception.message}")
                started = false
            }
        }.start()
    }

    private fun load() {
        if (closed || activity.isDestroyed || adView != null) return
        val size = currentSize()
        loadedWidthDp = size.width
        loadedHeightDp = size.height
        val view = AdView(activity)
        adView = view
        activity.placeBanner(view, anchor)
        requestAd(view, size)
    }

    private fun currentSize(): AdSize {
        val width = activity.bannerAdWidthDp(anchor)
        val height = activity.bannerAdHeightDp(anchor)
        if (height > 0) {
            return AdSize.getInlineAdaptiveBannerAdSize(width, height)
        }
        return AdSize.getLargeAnchoredAdaptiveBannerAdSize(activity, width)
    }

    private fun requestAd(view: AdView, size: AdSize) {
        val ticket = ++requestId
        view.loadAd(
            BannerAdRequest.Builder(unitName, size).build(),
            object : AdLoadCallback<BannerAd> {
                override fun onAdFailedToLoad(adError: LoadAdError) {
                    activity.runOnUiThread {
                        if (ticket != requestId) return@runOnUiThread
                        Log.w("Marino Framework", "Banner ad failed to load: $adError")
                        val shown = adView
                        adView = null
                        activity.removeBanner()
                        shown?.destroy()
                        started = false
                    }
                }
            }
        )
    }

    private fun bannerPlace(position: Any?): String {
        if (position == null || position is Undefined) return "bottom"
        val text = position as? String
        if (text == "top" || text == "bottom") return text
        throw IllegalArgumentException("Banner position must be \"top\" or \"bottom\".")
    }
}
