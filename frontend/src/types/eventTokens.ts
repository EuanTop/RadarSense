/**
 * RadarSense - 事件令牌类型定义
 *
 * 事件抽象层：将 LiDAR 点云数据转换为离散事件令牌
 * 用于 Gemini 3 时序语义推理
 *
 * 核心理念：Gemini 不是用来检测事件，而是用来推理事件背后的意图和关系
 */

// 事件令牌类型
export type EventTokenType =
  | 'ENTER_ZONE'   // 进入区域（首次检测到存在）
  | 'EXIT_ZONE'    // 离开区域（存在消失）
  | 'DWELL'        // 停留（低运动强度）
  | 'MOVE'         // 移动（高运动强度）
  | 'PAUSE'        // 暂停（运动强度显著下降）
  | 'RESUME'       // 恢复（运动强度显著上升）
  // 多目标交互事件
  | 'APPROACH'     // 两个目标接近
  | 'SEPARATE'     // 两个目标分离
  | 'CONVERGE'     // 多目标汇聚
  | 'SYNC_MOVE'    // 同步移动（可能是同行）

// 目标轨迹点
export interface TrackPoint {
  x: number
  y: number
  z: number
  timestamp: number
}

// 单个目标的追踪信息
export interface TrackedTarget {
  id: string                  // 目标 ID (如 "A", "B")
  entryTime: number           // 进入时间
  exitTime?: number           // 离开时间
  trajectory: TrackPoint[]    // 轨迹点
  avgSpeed: number            // 平均速度
  totalDistance: number       // 总移动距离
  dwellTime: number           // 停留时间
  entryDirection: string      // 进入方向 (如 "left", "right", "front")
  exitDirection?: string      // 离开方向
}

// 多目标关系
export interface TargetRelation {
  targetA: string
  targetB: string
  relationType: 'approaching' | 'separating' | 'parallel' | 'converged' | 'independent'
  minDistance: number         // 最小距离
  timeAtMinDistance: number   // 达到最小距离的时间
  syncScore: number           // 同步移动得分 (0-1)
}

// 单个事件令牌
export interface EventToken {
  type: EventTokenType
  timestamp: number           // Unix 时间戳（秒）
  relativeTime: number        // 相对于窗口开始的时间（秒）
  duration?: number           // 持续时间（仅用于 DWELL 事件）
  clusterCount?: number       // 检测到的人数
  avgMotionIntensity?: number // 平均运动强度 (0.0-1.0)
  // 多目标追踪信息
  targetId?: string           // 关联的目标 ID
  targetIds?: string[]        // 多目标事件涉及的目标
  position?: { x: number; y: number; z: number }  // 事件发生位置
  metadata?: {
    regionId?: string
    centroid?: { x: number; y: number; z: number }
    direction?: string        // 移动方向
    speed?: number            // 移动速度
  }
}

// 事件序列（用于发送给 Gemini）
export interface EventSequence {
  windowStart: number         // 窗口开始时间戳
  windowEnd: number           // 窗口结束时间戳
  tokens: EventToken[]        // 事件令牌列表
  summary: EventSummary       // 统计摘要
  // 多目标追踪数据
  targets?: TrackedTarget[]   // 追踪的目标列表
  relations?: TargetRelation[] // 目标间关系
}

// 事件统计摘要
export interface EventSummary {
  totalEnters: number         // 总进入次数
  totalExits: number          // 总离开次数
  maxDwellDuration: number    // 最长停留时间
  avgMotionIntensity: number  // 平均运动强度
  peakClusterCount: number    // 峰值人数
  // 多目标统计
  uniqueTargets?: number      // 独立目标数
  groupFormations?: number    // 群体形成次数
  avgInteractionTime?: number // 平均交互时间
}

// AI 提供商类型
export type AIProviderType = 'gemini' | 'custom'

// AI 提供商配置
export interface AIProvider {
  type: AIProviderType
  name: string
  apiKey: string
  baseURL?: string            // 自定义 API 的 Base URL
  selectedModel: string
  maxTokens: number
  temperature: number
}

// Gemini 洞察结果
export interface GeminiInsight {
  behaviorPattern: BehaviorPattern
  engagementState: EngagementState
  confidence: number          // 置信度 (0.0-1.0)
  reasoning: string           // 推理说明
  suggestedAction?: string    // 建议动作
  timestamp: number           // 分析时间戳
  // 深度推理结果
  socialRelation?: SocialRelation  // 社交关系推断
  intentInference?: string    // 意图推断
  anomalyScore?: number       // 异常得分 (0-1)
  narrativeSummary?: string   // 叙事性总结
}

// 行为模式
export type BehaviorPattern =
  | 'confident_entry'    // 自信进入
  | 'hesitant_approach'  // 犹豫接近
  | 'exploring'          // 探索中
  | 'loitering'          // 徘徊
  | 'quick_pass'         // 快速通过
  | 'repeated_entry'     // 反复进出
  | 'surveillance'       // 监视行为
  | 'waiting'            // 等待
  // 多目标行为模式
  | 'meeting'            // 会面（两人相遇）
  | 'following'          // 跟随
  | 'coordinated'        // 协调行动
  | 'handoff'            // 交接（一人等待另一人到来后一起离开）
  | 'unknown'            // 未知

// 参与状态
export type EngagementState =
  | 'engaged'      // 参与中
  | 'hesitant'     // 犹豫中
  | 'disengaged'   // 已离开
  | 'exploring'    // 探索中

// 社交关系推断
export type SocialRelation =
  | 'strangers'    // 陌生人
  | 'acquaintances' // 熟人
  | 'companions'   // 同伴
  | 'unknown'      // 未知
