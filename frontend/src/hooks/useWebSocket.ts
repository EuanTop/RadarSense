import { useState, useEffect, useCallback, useRef } from 'react';
import { Point3D, PointCloudMessage, ConnectionStatus, Statistics, LidarConnectionStatus, LidarConnectionMode, IntrusionEvent } from '../types/lidar';
import type { DetectionRegion, IntrusionAlert, ProjectionMode } from '../types/detection';

const DEFAULT_WS_URL = 'ws://localhost:8080';
const RECONNECT_INTERVAL = 3000;

export function useWebSocket(url: string = DEFAULT_WS_URL) {
  const [status, setStatus] = useState<ConnectionStatus>({
    connected: false,
    url,
    reconnecting: false,
  });
  
  const [latestMessage, setLatestMessage] = useState<PointCloudMessage | null>(null);
  const [statistics, setStatistics] = useState<Statistics>({
    fps: 0,
    pointCount: 0,
    totalFrames: 0,
    dataRate: 0,
  });

  // LiDAR 连接状态
  const [lidarStatus, setLidarStatus] = useState<LidarConnectionStatus>({
    status: 'disconnected',
    mode: 'none'
  });

  const wsRef = useRef<WebSocket | null>(null);
  const reconnectTimeoutRef = useRef<number>();
  const statsIntervalRef = useRef<number>();
  const frameCountRef = useRef(0);
  const bytesReceivedRef = useRef(0);
  const intrusionCallbackRef = useRef<((events: IntrusionEvent[]) => void) | null>(null);
  const configAckCallbackRef = useRef<((success: boolean, message: string) => void) | null>(null);
  const calibrationCompleteCallbackRef = useRef<((regionId: string, baselineCount: number) => void) | null>(null);
  const calibrationProgressCallbackRef = useRef<((regionId: string, current: number, total: number) => void) | null>(null);
  const serverReadyCallbackRef = useRef<(() => void) | null>(null);
  const savedConfigCallbackRef = useRef<((hasConfig: boolean, regionConfig: any, hasCalibration: boolean, calibrationData: any) => void) | null>(null);
  const clearCalibrationAckCallbackRef = useRef<((success: boolean, message: string) => void) | null>(null);

  const connect = useCallback(() => {
    if (wsRef.current?.readyState === WebSocket.OPEN) {
      return;
    }

    console.log('Connecting to WebSocket:', url);
    setStatus(prev => ({ ...prev, reconnecting: true }));

    try {
      const ws = new WebSocket(url);

      ws.onopen = () => {
        console.log('WebSocket connected');
        setStatus({ connected: true, url, reconnecting: false });
        frameCountRef.current = 0;
        bytesReceivedRef.current = 0;
      };

      ws.binaryType = 'arraybuffer';  // 设置接收二进制数据

      ws.onmessage = (event) => {
        try {
          // 检查是否为二进制数据
          if (event.data instanceof ArrayBuffer) {
            const buffer = new Uint8Array(event.data);
            const view = new DataView(event.data);

            // 解析Header (40 bytes)
            const point_count = view.getUint32(0, true);
            const timestamp = view.getFloat32(4, true);
            const frame_id = view.getUint32(8, true);
            const ring_num = view.getUint32(12, true);
            const sample_rate = view.getFloat32(16, true);
            const has_intrusion_flags = view.getUint32(20, true);
            const projection_count = view.getUint32(24, true);
            const motion_intensity = view.getFloat32(28, true);  // 运动强度 0.0-1.0
            const cluster_count = view.getUint32(32, true);  // 聚类数量（人数估计）
            const avg_motion_intensity = view.getFloat32(36, true);  // 人均运动强度 0.0-1.0

            // 直接创建Float32Array视图，避免创建中间对象
            const positions = new Float32Array(point_count * 3);
            const intensities = new Float32Array(point_count);
            const intrusionFlags = has_intrusion_flags ? new Uint8Array(point_count) : undefined;

            let offset = 40;  // 新的header大小
            for (let i = 0; i < point_count; i++) {
              positions[i * 3] = view.getFloat32(offset, true);
              positions[i * 3 + 1] = view.getFloat32(offset + 4, true);
              positions[i * 3 + 2] = view.getFloat32(offset + 8, true);
              intensities[i] = Math.min(view.getFloat32(offset + 12, true) / 3.0, 1.0);
              offset += 16;
            }

            // 读取入侵标记（如果存在）
            if (has_intrusion_flags && intrusionFlags) {
              for (let i = 0; i < point_count; i++) {
                intrusionFlags[i] = buffer[offset + i];
              }
              offset += point_count;
            }

            // 读取投影点（如果存在）
            let projectionPositions: Float32Array | undefined;
            if (projection_count > 0) {
              projectionPositions = new Float32Array(projection_count * 3);
              for (let i = 0; i < projection_count; i++) {
                projectionPositions[i * 3] = view.getFloat32(offset, true);
                projectionPositions[i * 3 + 1] = view.getFloat32(offset + 4, true);
                projectionPositions[i * 3 + 2] = view.getFloat32(offset + 8, true);
                offset += 12;
              }
            }

            // 读取cluster边界框（如果存在）
            let clusterBboxes: Float32Array | undefined;
            if (cluster_count > 0) {
              clusterBboxes = new Float32Array(cluster_count * 6);
              for (let i = 0; i < cluster_count; i++) {
                // min_x, min_y, min_z, max_x, max_y, max_z
                clusterBboxes[i * 6] = view.getFloat32(offset, true);
                clusterBboxes[i * 6 + 1] = view.getFloat32(offset + 4, true);
                clusterBboxes[i * 6 + 2] = view.getFloat32(offset + 8, true);
                clusterBboxes[i * 6 + 3] = view.getFloat32(offset + 12, true);
                clusterBboxes[i * 6 + 4] = view.getFloat32(offset + 16, true);
                clusterBboxes[i * 6 + 5] = view.getFloat32(offset + 20, true);
                offset += 24;
              }
            }

            const message: PointCloudMessage = {
              type: 'pointcloud',
              timestamp,
              frame_id,
              point_count,
              ring_num,
              sample_rate,
              points: [],  // 空数组，使用positions/intensities代替
              positions,
              intensities,
              intrusionFlags,  // 添加入侵标记
              projectionPositions,  // 添加投影点
              motionIntensity: motion_intensity,  // 添加运动强度
              clusterCount: cluster_count,  // 添加聚类数量
              avgMotionIntensity: avg_motion_intensity,  // 添加人均运动强度
              clusterBboxes  // 添加聚类边界框
            };

            setLatestMessage(message);
            frameCountRef.current++;
            bytesReceivedRef.current += buffer.length;

            setStatistics(prev => ({
              ...prev,
              pointCount: message.point_count,
              totalFrames: prev.totalFrames + 1,
            }));
          } else {
            // JSON格式（用于intrusion_alert和config_ack）
            const rawData = JSON.parse(event.data);

            if (rawData.type === 'pointcloud') {
              // 快速转换新的数组格式为Point3D数组
              const points: Point3D[] = [];
              const count = rawData.point_count;
              for (let i = 0; i < count; i++) {
                points.push({
                  x: rawData.x[i],
                  y: rawData.y[i],
                  z: rawData.z[i],
                  intensity: rawData.intensity[i],
                  ring: rawData.ring[i]
                });
              }

              const message: PointCloudMessage = {
                type: 'pointcloud',
                timestamp: rawData.timestamp,
                frame_id: rawData.frame_id,
                point_count: rawData.point_count,
                ring_num: rawData.ring_num,
                sample_rate: rawData.sample_rate,
                points
              };

              setLatestMessage(message);
              frameCountRef.current++;
              bytesReceivedRef.current += event.data.length;

              setStatistics(prev => ({
                ...prev,
                pointCount: message.point_count,
                totalFrames: prev.totalFrames + 1,
              }));
            } else if (rawData.type === 'intrusion_alert') {
              // Handle intrusion alert
              const alert = rawData as IntrusionAlert;
              if (intrusionCallbackRef.current && alert.events) {
                console.log('⚠️ INTRUSION:', alert.events);
                intrusionCallbackRef.current(alert.events as unknown as IntrusionEvent[]);
              }
            } else if (rawData.type === 'config_ack') {
              // Handle config acknowledgment
              if (configAckCallbackRef.current) {
                configAckCallbackRef.current(rawData.success, rawData.message);
                console.log('✅ Config ACK:', rawData.message);
              }
            } else if (rawData.type === 'calibration_complete') {
              // Handle calibration complete
              if (calibrationCompleteCallbackRef.current) {
                calibrationCompleteCallbackRef.current(rawData.region_id, rawData.baseline_count);
                console.log('✅ Calibration complete:', rawData.region_id, 'baseline:', rawData.baseline_count);
              }
            } else if (rawData.type === 'calibration_progress') {
              // Handle calibration progress
              if (calibrationProgressCallbackRef.current) {
                calibrationProgressCallbackRef.current(rawData.region_id, rawData.current, rawData.total);
                console.log('📊 Calibration progress:', rawData.current, '/', rawData.total, 'seconds');
              }
            } else if (rawData.type === 'lidar_connection_status') {
              // Handle LiDAR connection status
              setLidarStatus({
                status: rawData.status,
                mode: rawData.mode,
                error: rawData.error
              });
              console.log('📡 LiDAR status:', rawData.status, rawData.mode);
            } else if (rawData.type === 'server_ready') {
              // Handle server ready notification
              console.log('🚀 Server ready');
              if (serverReadyCallbackRef.current) {
                serverReadyCallbackRef.current();
              }
            } else if (rawData.type === 'saved_config') {
              // Handle saved config response
              console.log('📦 Saved config received:', rawData.has_config ? 'has config' : 'no config');
              if (savedConfigCallbackRef.current) {
                savedConfigCallbackRef.current(
                  rawData.has_config,
                  rawData.region_config,
                  rawData.has_calibration,
                  rawData.calibration_data
                );
              }
            } else if (rawData.type === 'clear_calibration_ack') {
              // Handle clear calibration acknowledgment
              console.log('🗑️ Clear calibration ACK:', rawData.message);
              if (clearCalibrationAckCallbackRef.current) {
                clearCalibrationAckCallbackRef.current(rawData.success, rawData.message);
              }
            }
          }
        } catch (error) {
          console.error('Failed to parse message:', error);
        }
      };

      ws.onerror = (error) => {
        console.error('WebSocket error:', error);
      };

      ws.onclose = () => {
        console.log('WebSocket disconnected');
        setStatus({ connected: false, url, reconnecting: false });

        // 自动重连
        reconnectTimeoutRef.current = window.setTimeout(() => {
          connect();
        }, RECONNECT_INTERVAL) as unknown as number;
      };

      wsRef.current = ws;
    } catch (error) {
      console.error('Failed to create WebSocket:', error);
      setStatus({ connected: false, url, reconnecting: false });
    }
  }, [url]);

  const disconnect = useCallback(() => {
    if (reconnectTimeoutRef.current) {
      clearTimeout(reconnectTimeoutRef.current);
    }
    
    if (wsRef.current) {
      wsRef.current.close();
      wsRef.current = null;
    }
    
    setStatus({ connected: false, url, reconnecting: false });
  }, [url]);

  const sendRegionConfig = useCallback((regions: DetectionRegion[], projectionMode?: ProjectionMode, minNeighborVoxels?: number) => {
    if (!wsRef.current || wsRef.current.readyState !== WebSocket.OPEN) {
      console.error('WebSocket not connected, cannot send region config');
      return;
    }

    const message: any = {
      type: 'region_config',
      regions: regions.map(r => ({
        id: r.id,
        name: r.name,
        enabled: r.enabled,
        shapes: r.shapes.map(s => {
          // 根据shape类型发送不同的数据
          if ((s.type as string) === 'mesh') {
            const meshShape = s as any;
            const result: any = {
              type: 'mesh',
              vertices: meshShape.vertices,
              indices: meshShape.indices
            };
            // 添加交互面数据（如果存在）
            if (meshShape.interactiveVertices && meshShape.interactiveIndices) {
              result.interactiveVertices = meshShape.interactiveVertices;
              result.interactiveIndices = meshShape.interactiveIndices;
              console.log('[sendRegionConfig] Including interactive surface:',
                meshShape.interactiveVertices.length / 3, 'vertices,',
                meshShape.interactiveIndices.length / 3, 'triangles');
            }
            return result;
          } else {
            return {
              type: s.type,
              center: s.center,
              size: s.size
            };
          }
        })
      }))
    };

    // 添加投影模式（如果指定）
    if (projectionMode) {
      message.projection_mode = projectionMode;
    }

    // 添加孤立体素过滤阈值（如果指定）
    if (minNeighborVoxels !== undefined) {
      message.min_neighbor_voxels = minNeighborVoxels;
    }

    // 详细打印每个区域的配置
    regions.forEach((region, idx) => {
      console.log(`[前端发送] Region ${idx + 1}: ${region.name}`);
      region.shapes.forEach((shape, shapeIdx) => {
        console.log(`  Shape ${shapeIdx + 1}: type=${shape.type}`);
        if ((shape.type as string) === 'mesh') {
          const meshShape = shape as any;
          console.log(`    vertices: ${meshShape.vertices?.length / 3} points`);
          console.log(`    triangles: ${meshShape.indices?.length / 3}`);
        } else {
          console.log(`    center: (${shape.center.x}, ${shape.center.y}, ${shape.center.z})`);
          console.log(`    size: (${shape.size.x}, ${shape.size.y}, ${shape.size.z})`);
        }
      });
    });

    wsRef.current.send(JSON.stringify(message));
    console.log('Sent region config');
  }, []);

  const sendPlaneConfig = useCallback((regionId: string, planes: any[]) => {
    if (!wsRef.current || wsRef.current.readyState !== WebSocket.OPEN) {
      console.error('WebSocket not connected, cannot send plane config');
      return;
    }

    const message = {
      type: 'plane_config',
      region_id: regionId,
      planes
    };

    wsRef.current.send(JSON.stringify(message));
    console.log('Sent plane config:', message);
  }, []);

  const sendDBSCANConfig = useCallback((regionId: string, epsilon: number, minPoints: number) => {
    if (!wsRef.current || wsRef.current.readyState !== WebSocket.OPEN) {
      console.error('WebSocket not connected, cannot send DBSCAN config');
      return;
    }

    const message = {
      type: 'dbscan_config',
      region_id: regionId,
      epsilon,
      minPoints
    };

    wsRef.current.send(JSON.stringify(message));
    console.log('Sent DBSCAN config:', message);
  }, []);

  const sendProjectionConfig = useCallback((
    regionId: string,
    projectionMode: ProjectionMode,
    radialCenter: { x: number; y: number; z: number }
  ) => {
    if (!wsRef.current || wsRef.current.readyState !== WebSocket.OPEN) {
      console.error('WebSocket not connected, cannot send projection config');
      return;
    }

    const message = {
      type: 'projection_config',
      region_id: regionId,
      projection_mode: projectionMode,
      radial_center: radialCenter
    };

    wsRef.current.send(JSON.stringify(message));
    console.log('Sent projection config:', message);
  }, []);

  // 发送检测参数更新（实时更新，不触发重新校准）
  const sendDetectionParams = useCallback((minNeighborVoxels: number) => {
    if (!wsRef.current || wsRef.current.readyState !== WebSocket.OPEN) {
      console.error('WebSocket not connected, cannot send detection params');
      return;
    }

    const message = {
      type: 'detection_params',
      min_neighbor_voxels: minNeighborVoxels
    };

    wsRef.current.send(JSON.stringify(message));
    console.log('Sent detection params:', message);
  }, []);

  const onIntrusionAlert = useCallback((callback: (events: IntrusionEvent[]) => void) => {
    intrusionCallbackRef.current = callback;
  }, []);

  const onConfigAck = useCallback((callback: (success: boolean, message: string) => void) => {
    configAckCallbackRef.current = callback;
  }, []);

  const onCalibrationComplete = useCallback((callback: (regionId: string, baselineCount: number) => void) => {
    calibrationCompleteCallbackRef.current = callback;
  }, []);

  const onCalibrationProgress = useCallback((callback: (regionId: string, current: number, total: number) => void) => {
    calibrationProgressCallbackRef.current = callback;
  }, []);

  // 发送连接模式变更请求
  const sendConnectionMode = useCallback((mode: LidarConnectionMode) => {
    if (wsRef.current?.readyState === WebSocket.OPEN) {
      wsRef.current.send(JSON.stringify({
        type: 'set_connection_mode',
        mode: mode
      }));
      console.log('Sent connection mode:', mode);
    }
  }, []);

  // 请求当前连接状态
  const requestConnectionStatus = useCallback(() => {
    if (wsRef.current?.readyState === WebSocket.OPEN) {
      wsRef.current.send(JSON.stringify({
        type: 'get_connection_status'
      }));
    }
  }, []);

  // 请求保存的配置
  const requestSavedConfig = useCallback(() => {
    if (wsRef.current?.readyState === WebSocket.OPEN) {
      wsRef.current.send(JSON.stringify({
        type: 'request_saved_config'
      }));
      console.log('Requested saved config');
    }
  }, []);

  // 清除校准数据
  const clearCalibration = useCallback(() => {
    if (wsRef.current?.readyState === WebSocket.OPEN) {
      wsRef.current.send(JSON.stringify({
        type: 'clear_calibration'
      }));
      console.log('Sent clear calibration request');
    }
  }, []);

  // 设置服务器就绪回调
  const onServerReady = useCallback((callback: () => void) => {
    serverReadyCallbackRef.current = callback;
  }, []);

  // 设置保存配置回调
  const onSavedConfig = useCallback((callback: (hasConfig: boolean, regionConfig: any, hasCalibration: boolean, calibrationData: any) => void) => {
    savedConfigCallbackRef.current = callback;
  }, []);

  // 设置清除校准确认回调
  const onClearCalibrationAck = useCallback((callback: (success: boolean, message: string) => void) => {
    clearCalibrationAckCallbackRef.current = callback;
  }, []);

  // 计算FPS和数据速率
  useEffect(() => {
    statsIntervalRef.current = window.setInterval(() => {
      const fps = frameCountRef.current;
      const dataRate = bytesReceivedRef.current / 1024; // KB/s

      setStatistics(prev => ({
        ...prev,
        fps,
        dataRate,
      }));

      frameCountRef.current = 0;
      bytesReceivedRef.current = 0;
    }, 1000) as unknown as number;

    return () => {
      if (statsIntervalRef.current) {
        clearInterval(statsIntervalRef.current);
      }
    };
  }, []);

  // 初始连接
  useEffect(() => {
    connect();

    return () => {
      disconnect();
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [url]); // Only reconnect when URL changes

  return {
    status,
    latestMessage,
    statistics,
    lidarStatus,
    connect,
    disconnect,
    sendRegionConfig,
    sendPlaneConfig,
    sendDBSCANConfig,
    sendProjectionConfig,
    sendDetectionParams,
    sendConnectionMode,
    requestConnectionStatus,
    requestSavedConfig,
    clearCalibration,
    onIntrusionAlert,
    onConfigAck,
    onCalibrationComplete,
    onCalibrationProgress,
    onServerReady,
    onSavedConfig,
    onClearCalibrationAck,
  };
}
