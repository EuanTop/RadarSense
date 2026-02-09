/**
 * RadarSense - 事件抽象层
 *
 * 将 LiDAR 点云数据转换为离散事件令牌
 * 核心功能：ENTER/EXIT/DWELL/PAUSE/RESUME 事件检测
 */

import type { PointCloudMessage } from '../types/lidar'
import type {
  EventToken,
  EventTokenType,
  EventSequence,
  EventSummary
} from '../types/eventTokens'

// 事件检测阈值配置
const CONFIG = {
  WINDOW_SIZE: 45,              // 事件窗口大小（秒）
  DWELL_MOTION_THRESHOLD: 0.15, // 低于此值视为停留
  MOTION_CHANGE_THRESHOLD: 0.3, // 运动强度显著变化阈值
  MIN_DWELL_DURATION: 2.0,      // 最小停留时间（秒）
  PRESENCE_DEBOUNCE: 3,         // 存在检测防抖帧数
}

/**
 * 事件令牌生成器
 * 将连续的点云数据流转换为离散事件序列
 */
export class EventTokenizer {
  private windowSize: number
  private tokens: EventToken[] = []
  private windowStart: number = 0

  // 状态追踪
  private lastPresent: boolean = false
  private lastMotionIntensity: number = 0
  private dwellStartTime: number | null = null
  private lastClusterCount: number = 0
  private presenceCounter: number = 0  // 防抖计数器

  constructor(windowSize: number = CONFIG.WINDOW_SIZE) {
    this.windowSize = windowSize
  }

  /**
   * 处理单帧点云数据，生成事件令牌
   */
  processFrame(message: PointCloudMessage): EventToken | null {
    const now = message.timestamp
    const isPresent = (message.clusterCount ?? 0) > 0
    const motionIntensity = message.avgMotionIntensity ?? 0
    const clusterCount = message.clusterCount ?? 0

    // 初始化窗口
    if (this.windowStart === 0) {
      this.windowStart = now
    }

    // 滑动窗口
    if (now - this.windowStart > this.windowSize) {
      this.slideWindow(now)
    }

    let newToken: EventToken | null = null

    // 存在检测（带防抖）
    if (isPresent) {
      this.presenceCounter = Math.min(this.presenceCounter + 1, CONFIG.PRESENCE_DEBOUNCE + 1)
    } else {
      this.presenceCounter = Math.max(this.presenceCounter - 1, 0)
    }

    const stablePresent = this.presenceCounter >= CONFIG.PRESENCE_DEBOUNCE

    // ENTER_ZONE 检测：首次稳定检测到存在
    if (stablePresent && !this.lastPresent) {
      newToken = this.createToken('ENTER_ZONE', now, { clusterCount })
      this.dwellStartTime = now
    }
    // EXIT_ZONE 检测：存在消失
    else if (!stablePresent && this.lastPresent) {
      // 先关闭进行中的 DWELL 事件
      if (this.dwellStartTime !== null) {
        const dwellDuration = now - this.dwellStartTime
        if (dwellDuration >= CONFIG.MIN_DWELL_DURATION) {
          this.tokens.push(this.createToken('DWELL', this.dwellStartTime, {
            duration: dwellDuration,
            avgMotionIntensity: this.lastMotionIntensity
          }))
        }
        this.dwellStartTime = null
      }
      newToken = this.createToken('EXIT_ZONE', now)
    }
    // 运动状态变化检测（存在时）
    else if (stablePresent) {
      const motionDelta = motionIntensity - this.lastMotionIntensity

      // PAUSE 检测：运动强度显著下降
      if (motionDelta < -CONFIG.MOTION_CHANGE_THRESHOLD &&
          motionIntensity < CONFIG.DWELL_MOTION_THRESHOLD) {
        newToken = this.createToken('PAUSE', now, { avgMotionIntensity: motionIntensity })
      }
      // RESUME 检测：运动强度显著上升
      else if (motionDelta > CONFIG.MOTION_CHANGE_THRESHOLD &&
               this.lastMotionIntensity < CONFIG.DWELL_MOTION_THRESHOLD) {
        newToken = this.createToken('RESUME', now, { avgMotionIntensity: motionIntensity })
      }
    }

    // 更新状态
    this.lastPresent = stablePresent
    this.lastMotionIntensity = motionIntensity
    this.lastClusterCount = clusterCount

    if (newToken) {
      this.tokens.push(newToken)
    }

    return newToken
  }

  /**
   * 获取当前事件序列
   */
  getEventSequence(): EventSequence {
    return {
      windowStart: this.windowStart,
      windowEnd: Date.now() / 1000,
      tokens: [...this.tokens],
      summary: this.calculateSummary()
    }
  }

  /**
   * 获取用于 AI 分析的简化事件列表
   */
  getSimplifiedEvents(): Array<{
    event: string
    t: number
    duration?: number
    people?: number
    motion?: string
  }> {
    return this.tokens.map(t => ({
      event: t.type,
      t: Math.round(t.relativeTime),
      ...(t.duration && { duration: Math.round(t.duration) }),
      ...(t.clusterCount && { people: t.clusterCount }),
      ...(t.avgMotionIntensity !== undefined && {
        motion: Math.round(t.avgMotionIntensity * 100) + '%'
      })
    }))
  }

  /**
   * 重置令牌生成器
   */
  reset(): void {
    this.tokens = []
    this.windowStart = 0
    this.lastPresent = false
    this.lastMotionIntensity = 0
    this.dwellStartTime = null
    this.lastClusterCount = 0
    this.presenceCounter = 0
  }

  /**
   * 创建事件令牌
   */
  private createToken(
    type: EventTokenType,
    timestamp: number,
    extra?: Partial<EventToken>
  ): EventToken {
    return {
      type,
      timestamp,
      relativeTime: timestamp - this.windowStart,
      ...extra
    }
  }

  /**
   * 滑动窗口
   */
  private slideWindow(now: number): void {
    const cutoff = now - this.windowSize
    this.tokens = this.tokens.filter(t => t.timestamp >= cutoff)
    this.windowStart = cutoff
  }

  /**
   * 计算事件统计摘要
   */
  private calculateSummary(): EventSummary {
    const enters = this.tokens.filter(t => t.type === 'ENTER_ZONE')
    const exits = this.tokens.filter(t => t.type === 'EXIT_ZONE')
    const dwells = this.tokens.filter(t => t.type === 'DWELL')

    return {
      totalEnters: enters.length,
      totalExits: exits.length,
      maxDwellDuration: Math.max(0, ...dwells.map(t => t.duration ?? 0)),
      avgMotionIntensity: this.lastMotionIntensity,
      peakClusterCount: this.lastClusterCount
    }
  }
}
