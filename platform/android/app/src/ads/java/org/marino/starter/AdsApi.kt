package org.marino.starter

import android.util.Log
import android.os.Looper
import com.google.android.libraries.ads.mobile.sdk.MobileAds
import com.google.android.libraries.ads.mobile.sdk.banner.AdSize
import com.google.android.libraries.ads.mobile.sdk.banner.AdView
import com.google.android.libraries.ads.mobile.sdk.banner.BannerAd
import com.google.android.libraries.ads.mobile.sdk.banner.BannerAdRequest
import com.google.android.libraries.ads.mobile.sdk.common.AdLoadCallback
import com.google.android.libraries.ads.mobile.sdk.common.LoadAdError
import com.google.android.libraries.ads.mobile.sdk.initialization.InitializationConfig

class AdsApi(private val activity: MainActivity) : AdsSession {
    private var adView: AdView? = null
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

    fun banner() {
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
        Thread {
            try {
                MobileAds.initialize(
                    activity,
                    InitializationConfig.Builder(appId).build()
                ) { }
                activity.runOnUiThread { load(unit) }
            } catch (exception: Exception) {
                Log.w("Marino Framework", "Banner ad failed to start: ${exception.message}")
                started = false
            }
        }.start()
    }

    private fun load(unit: String) {
        if (closed || activity.isDestroyed || adView != null) return
        val metrics = activity.resources.displayMetrics
        val width = (metrics.widthPixels / metrics.density).toInt().coerceAtLeast(1)
        val size = AdSize.getLargeAnchoredAdaptiveBannerAdSize(activity, width)
        val view = AdView(activity)
        adView = view
        activity.placeBanner(view)
        view.loadAd(
            BannerAdRequest.Builder(unit, size).build(),
            object : AdLoadCallback<BannerAd> {
                override fun onAdFailedToLoad(adError: LoadAdError) {
                    activity.runOnUiThread {
                        Log.w("Marino Framework", "Banner ad failed to load: $adError")
                        val view = adView
                        adView = null
                        activity.removeBanner()
                        view?.destroy()
                        started = false
                    }
                }
            }
        )
    }
}
