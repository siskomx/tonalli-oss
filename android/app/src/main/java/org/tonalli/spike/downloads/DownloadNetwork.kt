package org.tonalli.spike.downloads

import android.net.NetworkCapabilities
import android.net.NetworkRequest

/** Wi-Fi or a cable by default. "Any connection" also allows paid mobile data and VPNs. */
internal object DownloadNetwork {
    fun request(any: Boolean): NetworkRequest {
        val request = NetworkRequest.Builder().addCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)
        return if (any) request.removeCapability(NetworkCapabilities.NET_CAPABILITY_NOT_VPN).build()
        // Several transports mean "any one of these".
        else request.addTransportType(NetworkCapabilities.TRANSPORT_WIFI).addTransportType(NetworkCapabilities.TRANSPORT_ETHERNET).build()
    }
    fun allows(capabilities: NetworkCapabilities?, any: Boolean) = capabilities != null &&
        capabilities.hasCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET) &&
        (any || capabilities.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) || capabilities.hasTransport(NetworkCapabilities.TRANSPORT_ETHERNET))
}
