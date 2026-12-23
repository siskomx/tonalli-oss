// Only the Tonalli iPhone app identifies itself this way; Safari and the other shells do not.
export const iosShell = (userAgent = navigator.userAgent) => /TonalliNative\/iOS/.test(userAgent);
export const androidShell = (userAgent = navigator.userAgent) => /TonalliNative\//.test(userAgent) && /Android/.test(userAgent);
