// 检测区域相关类型定义

// 投影模式
export type ProjectionMode = 'none' | 'radial_full' | 'radial_horizontal' | 'plane_xoz' | 'plane_xoy' | 'plane_yoz'

// 判断是否为平面投影模式
export const isPlaneProjection = (mode: ProjectionMode): boolean => {
  return mode === 'plane_xoz' || mode === 'plane_xoy' || mode === 'plane_yoz'
}

export interface Box {
  type: 'box'
  center: { x: number; y: number; z: number }
  size: { x: number; y: number; z: number }
}

export type Shape = Box  // 未来可扩展：| Cylinder | Sphere

export interface DetectionRegion {
  id: string
  name: string
  enabled: boolean
  shapes: Shape[]
}

export interface IntrusionEvent {
  region_id: string
  region_name: string
  timestamp: number
  point_count: number
  centroid: { x: number; y: number; z: number }
  sample_points: Array<{ x: number; y: number; z: number }>
}

export interface IntrusionAlert {
  type: 'intrusion_alert'
  events: IntrusionEvent[]
}

export interface RegionConfig {
  type: 'region_config'
  regions: DetectionRegion[]
}

export interface ConfigAck {
  type: 'config_ack'
  success: boolean
  message: string
  region_count: number
}

export interface ProjectionConfig {
  type: 'projection_config'
  region_id?: string
  projection_mode: ProjectionMode
  radial_center: { x: number; y: number; z: number }
}

export interface ProjectionConfigAck {
  type: 'projection_config_ack'
  success: boolean
  message: string
}
