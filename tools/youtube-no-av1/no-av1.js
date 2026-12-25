// 유튜브가 "AV1을 재생할 수 있나?"라고 물으면 "아니요"라고 답한다. 다른 형식은 원래대로 둔다.
(() => {
  const isAv1 = (t) => /av01|av1/i.test(String(t || ''));

  for (const name of ['MediaSource', 'ManagedMediaSource', 'WebKitMediaSource']) {
    const MS = globalThis[name];
    if (!MS || !MS.isTypeSupported) continue;
    const orig = MS.isTypeSupported.bind(MS);
    MS.isTypeSupported = (t) => (isAv1(t) ? false : orig(t));
  }

  const canPlay = HTMLMediaElement.prototype.canPlayType;
  HTMLMediaElement.prototype.canPlayType = function (t) {
    return isAv1(t) ? '' : canPlay.call(this, t);
  };

  const mc = navigator.mediaCapabilities;
  if (mc && mc.decodingInfo) {
    const orig = mc.decodingInfo.bind(mc);
    mc.decodingInfo = (cfg) =>
      isAv1(cfg && cfg.video && cfg.video.contentType)
        ? Promise.resolve({ supported: false, smooth: false, powerEfficient: false, configuration: cfg })
        : orig(cfg);
  }
})();
