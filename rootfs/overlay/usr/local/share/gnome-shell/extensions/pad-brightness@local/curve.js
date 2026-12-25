// SPDX-FileCopyrightText: 2026 birdhead76
// SPDX-License-Identifier: GPL-2.0-or-later
// 조도(lux) → 화면 밝기(0..1, 백라이트 전류 비율). GNOME 없이 시험할 수 있게 따로 둔다.
// 표의 값은 순정 값이 아니라 직접 정한 것. 너무 밝거나 어두우면 여기를 고친다.
export const CURVE = [
    [0, 0.025], [5, 0.05], [20, 0.10], [50, 0.16], [100, 0.22],
    [300, 0.33], [800, 0.50], [2000, 0.75], [5000, 1.0],
];
export const MIN = 0.012;
const DEADBAND = 0.14;      // 목표가 약 15% 넘게 달라져야 움직이기 시작
const TAU_UP = 1.2;         // 밝아질 때(초)
const TAU_DOWN = 3.0;       // 어두워질 때(초)
const TAU_SENSOR = 1.0;     // 센서 값 다듬기(초)

export function curve(lux) {
    if (!(lux > 0))
        return CURVE[0][1];
    for (let i = 1; i < CURVE.length; i++) {
        const [x1, y1] = CURVE[i];
        if (lux <= x1) {
            const [x0, y0] = CURVE[i - 1];
            const t = (Math.log1p(lux) - Math.log1p(x0)) / (Math.log1p(x1) - Math.log1p(x0));
            return Math.exp(Math.log(y0) + t * (Math.log(y1) - Math.log(y0)));
        }
    }
    return CURVE[CURVE.length - 1][1];
}

// bias = 사용자가 막대를 옮겨 정한 배율(1이면 표 그대로)
export function target(level, bias) {
    return Math.min(1, Math.max(MIN, level * bias));
}

// 아주 어두운 데서 막대를 끝까지 올리면 배율이 지나치게 커진다.
// 조명이 바뀌는 동안 1/4~4배 안으로 조금씩 되돌린다.
export function relaxBias(bias) {
    const limit = Math.log(4), b = Math.log(bias);
    if (Math.abs(b) <= limit)
        return bias;
    return Math.exp(Math.sign(b) * (limit + (Math.abs(b) - limit) * 0.96));
}

export class Follower {
    constructor() {
        this.level = null;      // 지금 밝기(막대 적용 전)
        this._lux = null;       // 다듬은 log(1+lux)
        this._moving = false;
    }

    // 지금 센서 값과 지난 시간으로 한 걸음. 계속 불러야 하면 true
    step(lux, dt) {
        const raw = Math.log1p(Math.max(0, lux));
        if (this._lux === null) {
            this._lux = raw;
            this.level = curve(lux);
            return false;
        }
        this._lux += (raw - this._lux) * (1 - Math.exp(-dt / TAU_SENSOR));
        const settled = Math.abs(raw - this._lux) < 0.02;
        const diff = Math.log(curve(Math.expm1(this._lux))) - Math.log(this.level);
        if (!this._moving && Math.abs(diff) > DEADBAND)
            this._moving = true;
        if (this._moving) {
            const tau = diff > 0 ? TAU_UP : TAU_DOWN;
            this.level *= Math.exp(diff * (1 - Math.exp(-dt / tau)));
            if (Math.abs(diff) < 0.01)
                this._moving = false;
        }
        return this._moving || !settled;
    }
}
