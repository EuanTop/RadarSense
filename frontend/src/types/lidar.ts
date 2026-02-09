export interface Point3D {
  x: number;
  y: number;
  z: number;
  intensity: number;
  ring: number;
}

export interface PointCloudMessage {
  type: 'pointcloud';
  timestamp: number;
  frame_id: number;
  point_count: number;
  ring_num: number;
  sample_rate: number;
  points: Point3D[];
  // 二进制优化：直接传递Float32Array，避免创建中间对象
  positions?: Float32Array;
  intensities?: Float32Array;
  intrusionFlags?: Uint8Array;  // 入侵标记数组（0=正常，1=入侵）
  projectionPositions?: Float32Array;  // 投影点位置数组（每3个float为一个点的xyz）
  motionIntensity?: number;  // 运动强度 (0.0-1.0)
  clusterCount?: number;  // 聚类数量（人数估计）
  avgMotionIntensity?: number;  // 人均运动强度 (0.0-1.0)
  clusterBboxes?: Float32Array;  // 聚类边界框数组（每6个float为一个bbox: min_x, min_y, min_z, max_x, max_y, max_z）
}

export interface ConnectionStatus {
  connected: boolean;
  url: string;
  reconnecting: boolean;
}

export interface Statistics {
  fps: number;
  pointCount: number;
  totalFrames: number;
  dataRate: number; // KB/s
}

export interface CalibrationProgress {
  type: 'calibration_progress';
  region_id: string;
  current: number;
  total: number;
}

export interface CalibrationComplete {
  type: 'calibration_complete';
  region_id: string;
  baseline_count: number;
}

export interface Cluster {
  points?: Point3D[];
  centroid: Point3D;
  bbox_min: Point3D;
  bbox_max: Point3D;
  point_count: number;
}

export interface ProjectedPoint {
  original: Point3D;
  projected: Point3D;
  distance: number;
}

export interface InteractionPlane {
  id: string;
  name: string;
  origin: Point3D;
  u_axis: Point3D;
  v_axis: Point3D;
  normal: Point3D;
  width: number;
  height: number;
}

export interface DBSCANConfig {
  epsilon: number;
  minPoints: number;
}

export interface IntrusionEvent {
  region_id: string;
  region_name: string;
  clusters: Cluster[];
  projections: ProjectedPoint[];
  timestamp: number;
  start_time: number;      // 事件开始时间
  duration: number;        // 持续时间（秒）
  is_ongoing: boolean;     // 是否正在进行中
  total_point_count: number;
}

// LiDAR 连接模式
export type LidarConnectionMode = 'auto' | 'udp' | 'serial';

// LiDAR 连接状态
export interface LidarConnectionStatus {
  status: 'disconnected' | 'connecting_udp' | 'connecting_serial' |
          'connected_udp' | 'connected_serial' | 'failed';
  mode: 'udp' | 'serial' | 'none';
  error?: string;
}
