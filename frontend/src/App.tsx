import { useState, useRef, useCallback, useEffect } from 'react';
import { useTranslation } from 'react-i18next';
import { useWebSocket } from './hooks/useWebSocket';
import { useMockData, MockScenario } from './hooks/useMockData';
import PointCloudViewer from './components/PointCloudViewer';
import { IntrusionAlerts } from './components/IntrusionAlerts';
import { GeminiInsights } from './components/GeminiInsights';
import { GeminiSettings } from './components/GeminiSettings';
import { useGeminiInsights } from './hooks/useGeminiInsights';
import type { DetectionRegion, ProjectionMode } from './types/detection';
import type { LidarConnectionMode, IntrusionEvent } from './types/lidar';
import type { ModelLoadStatus } from './components/SpaceModel';
import * as THREE from 'three';
import './App.css';

// 区域类型
type RegionType = 'box' | 'model';

// 模型变换状态
interface ModelTransform {
  position: { x: number; y: number; z: number };
  rotation: { x: number; y: number; z: number };
  scale: { x: number; y: number; z: number };
}

// 持久化模型变换的工具函数
const MODEL_TRANSFORM_STORAGE_KEY = 'unilidar_model_transforms';

function saveModelTransform(modelName: string, transform: ModelTransform): void {
  try {
    const stored = localStorage.getItem(MODEL_TRANSFORM_STORAGE_KEY);
    const transforms: Record<string, ModelTransform> = stored ? JSON.parse(stored) : {};
    transforms[modelName] = transform;
    localStorage.setItem(MODEL_TRANSFORM_STORAGE_KEY, JSON.stringify(transforms));
    console.log('[App] Saved transform for model:', modelName, transform);
  } catch (e) {
    console.warn('[App] Failed to save model transform:', e);
  }
}

function loadModelTransform(modelName: string): ModelTransform | null {
  try {
    const stored = localStorage.getItem(MODEL_TRANSFORM_STORAGE_KEY);
    if (!stored) return null;
    const transforms: Record<string, ModelTransform> = JSON.parse(stored);
    const transform = transforms[modelName];
    if (transform) {
      console.log('[App] Loaded saved transform for model:', modelName, transform);
      return transform;
    }
    return null;
  } catch (e) {
    console.warn('[App] Failed to load model transform:', e);
    return null;
  }
}

// 应用变换到顶点数据
function applyTransformToVertices(
  vertices: number[],
  transform: ModelTransform
): number[] {
  const matrix = new THREE.Matrix4();
  const position = new THREE.Vector3(transform.position.x, transform.position.y, transform.position.z);
  const rotation = new THREE.Euler(transform.rotation.x, transform.rotation.y, transform.rotation.z);
  const scale = new THREE.Vector3(transform.scale.x, transform.scale.y, transform.scale.z);
  const quaternion = new THREE.Quaternion().setFromEuler(rotation);

  matrix.compose(position, quaternion, scale);

  const transformedVertices: number[] = [];
  for (let i = 0; i < vertices.length; i += 3) {
    const vertex = new THREE.Vector3(vertices[i], vertices[i + 1], vertices[i + 2]);
    vertex.applyMatrix4(matrix);
    transformedVertices.push(vertex.x, vertex.y, vertex.z);
  }

  return transformedVertices;
}

function App() {
  const { t, i18n } = useTranslation();
  const [wsUrl, setWsUrl] = useState('ws://localhost:8080');
  const {
    status,
    latestMessage,
    statistics,
    lidarStatus,
    sendRegionConfig,
    sendPlaneConfig,
    // sendDBSCANConfig,
    sendProjectionConfig,
    sendDetectionParams,
    sendConnectionMode,
    // requestConnectionStatus,
    requestSavedConfig,
    clearCalibration,
    onIntrusionAlert,
    onConfigAck,
    onCalibrationComplete,
    onCalibrationProgress,
    onServerReady,
    onSavedConfig,
    onClearCalibrationAck
  } = useWebSocket(wsUrl);

  const [regions, setRegions] = useState<DetectionRegion[]>([]);
  const [intrusionEvents, setIntrusionEvents] = useState<IntrusionEvent[]>([]);
  const [isSendingConfig, setIsSendingConfig] = useState(false);
  const [transformMode, setTransformMode] = useState<'translate' | 'rotate' | 'scale'>('translate');
  const [selectedFace, setSelectedFace] = useState<string | null>(null);
  const [faceSelectionMode, setFaceSelectionMode] = useState(false);
  const [isCalibrating, setIsCalibrating] = useState(false);
  const [calibrationProgress, setCalibrationProgress] = useState({ current: 0, total: 40 });
  const [selectedRegionIndex, setSelectedRegionIndex] = useState<number | null>(null);
  const [selectedLidarMode, setSelectedLidarMode] = useState<LidarConnectionMode>('auto');
  const [projectionMode, setProjectionMode] = useState<ProjectionMode>('none');
  const [isDetecting, setIsDetecting] = useState(false);
  const [minNeighborVoxels, setMinNeighborVoxels] = useState<number>(0);  // 孤立体素过滤阈值

  // Gemini AI 分析状态
  const [geminiEnabled, setGeminiEnabled] = useState(false);
  const [showGeminiSettings, setShowGeminiSettings] = useState(false);

  // 模拟模式状态
  const [simulationEnabled, setSimulationEnabled] = useState(false);
  const [simulationScenario, setSimulationScenario] = useState<MockScenario>('walking');
  const [simulationFps, setSimulationFps] = useState(20);

  // 模拟数据 hook
  const mockData = useMockData({
    fps: simulationFps,
    scenario: simulationScenario,
    noiseLevel: 0.1,
    projectionMode: projectionMode,
    regions: regions
    // 注意：移除了 isDetecting，由 mockData.backendState 内部管理
  });

  // Gemini AI 分析 hook
  const geminiInsights = useGeminiInsights({
    enabled: geminiEnabled && (simulationEnabled ? mockData.backendState.isDetecting : isDetecting),
    callInterval: 5
  });

  // 根据模式选择数据源
  const activeMessage = simulationEnabled && mockData.isRunning ? mockData.latestMessage : latestMessage;
  const activeStatistics = simulationEnabled && mockData.isRunning ? mockData.statistics : statistics;

  // 根据模式选择检测状态
  // 真实模式：使用本地 isDetecting 状态
  // 模拟模式：使用 mockData.backendState.isDetecting
  const activeIsDetecting = simulationEnabled ? mockData.backendState.isDetecting : isDetecting;
  const activeIsCalibrating = simulationEnabled ? mockData.backendState.isCalibrating : isCalibrating;
  const activeCalibrationProgress = simulationEnabled ? mockData.backendState.calibrationProgress : calibrationProgress;

  // 模拟模式下生成入侵事件
  useEffect(() => {
    if (!simulationEnabled || !mockData.backendState.isDetecting || !mockData.latestMessage) return;

    const msg = mockData.latestMessage;
    if (msg.clusterCount && msg.clusterCount > 0) {
      // 生成模拟入侵事件（匹配 IntrusionEvent 类型）
      const now = Date.now() / 1000;
      const newEvent: IntrusionEvent = {
        region_id: 'simulation',
        region_name: t('simulation.region'),
        clusters: [],  // 模拟模式下不生成详细聚类数据
        projections: [],
        timestamp: msg.timestamp,
        start_time: now,
        duration: 0,
        is_ongoing: true,
        total_point_count: Math.floor(msg.point_count * 0.1)  // 约10%的点是入侵点
      };

      setIntrusionEvents(prev => {
        // 检查是否已有进行中的事件
        const hasOngoing = prev.some(e => e.is_ongoing);
        if (hasOngoing) {
          // 更新现有事件的持续时间和点数
          return prev.map(e => e.is_ongoing ? {
            ...e,
            total_point_count: newEvent.total_point_count,
            timestamp: newEvent.timestamp,
            duration: now - e.start_time
          } : e);
        } else {
          // 添加新事件
          return [newEvent, ...prev].slice(0, 50);
        }
      });
    } else {
      // 没有检测到人，结束进行中的事件
      setIntrusionEvents(prev =>
        prev.map(e => e.is_ongoing ? { ...e, is_ongoing: false } : e)
      );
    }
  }, [simulationEnabled, mockData.backendState.isDetecting, mockData.latestMessage]);

  // Gemini AI 帧处理
  useEffect(() => {
    if (!geminiEnabled || !activeMessage) return;
    const isCurrentlyDetecting = simulationEnabled ? mockData.backendState.isDetecting : isDetecting;
    if (!isCurrentlyDetecting) return;

    geminiInsights.processFrame(activeMessage, intrusionEvents);
  }, [activeMessage, geminiEnabled, simulationEnabled, mockData.backendState.isDetecting, isDetecting, intrusionEvents]);

  // 区域类型和模型状态
  const [regionType, setRegionType] = useState<RegionType>('box');
  const [modelUrl, setModelUrl] = useState<string | null>(null);
  const [modelFileName, setModelFileName] = useState<string | null>(null);  // 保存实际文件名
  const [modelStatus, setModelStatus] = useState<ModelLoadStatus>({
    loaded: false,
    loading: false,
    error: null,
    interactiveFaceCount: 0,
    totalFaceCount: 0,
    modelName: null
  });
  const [modelTransform, setModelTransform] = useState<ModelTransform>({
    position: { x: 0, y: 0, z: 0 },
    rotation: { x: 0, y: 0, z: 0 },
    scale: { x: 1, y: 1, z: 1 }
  });
  const fileInputRef = useRef<HTMLInputElement>(null);
  const modelNameRef = useRef<string | null>(null);  // 用于追踪当前模型名称

  // 当模型文件名改变时，恢复保存的变换
  useEffect(() => {
    if (modelFileName) {
      const savedTransform = loadModelTransform(modelFileName);
      if (savedTransform) {
        setModelTransform(savedTransform);
        console.log('[App] Restored transform for model:', modelFileName, savedTransform);
      } else {
        // 没有保存的变换，重置为默认值
        setModelTransform({
          position: { x: 0, y: 0, z: 0 },
          rotation: { x: 0, y: 0, z: 0 },
          scale: { x: 1, y: 1, z: 1 }
        });
        console.log('[App] No saved transform for model:', modelFileName);
      }
      modelNameRef.current = modelFileName;
    }
  }, [modelFileName]);

  // 当模型变换改变时，保存变换（防抖）
  useEffect(() => {
    if (!modelNameRef.current || !modelStatus.loaded) return;

    // 防抖：延迟500ms保存
    const timer = setTimeout(() => {
      if (modelNameRef.current) {
        saveModelTransform(modelNameRef.current, modelTransform);
      }
    }, 500);

    return () => clearTimeout(timer);
  }, [modelTransform, modelStatus.loaded]);

  // 处理文件选择
  const handleFileSelect = useCallback((event: React.ChangeEvent<HTMLInputElement>) => {
    const file = event.target.files?.[0];
    if (!file) return;

    // 检查文件类型
    const validExtensions = ['.glb', '.gltf'];
    const ext = file.name.toLowerCase().substring(file.name.lastIndexOf('.'));
    if (!validExtensions.includes(ext)) {
      setModelStatus({
        loaded: false,
        loading: false,
        error: t('model.unsupportedFormat', { ext }),
        interactiveFaceCount: 0,
        totalFaceCount: 0,
        modelName: null
      });
      return;
    }

    // 释放之前的URL
    if (modelUrl) {
      URL.revokeObjectURL(modelUrl);
    }

    // 保存文件名（用于持久化变换）
    setModelFileName(file.name);
    console.log('[App] Selected model file:', file.name);

    // 创建新的URL
    const url = URL.createObjectURL(file);
    setModelUrl(url);

    // 重置文件输入
    event.target.value = '';
  }, [modelUrl]);

  // 移除模型
  const handleRemoveModel = useCallback(() => {
    if (modelUrl) {
      URL.revokeObjectURL(modelUrl);
    }
    setModelUrl(null);
    setModelFileName(null);
    setModelStatus({
      loaded: false,
      loading: false,
      error: null,
      interactiveFaceCount: 0,
      totalFaceCount: 0,
      modelName: null
    });
  }, [modelUrl]);

  // Handle intrusion alerts from WebSocket
  onIntrusionAlert((events: IntrusionEvent[]) => {
    setIntrusionEvents(prev => [...events, ...prev].slice(0, 50)); // Keep last 50 events
  });

  // Handle config acknowledgment
  onConfigAck((success: boolean, message: string) => {
    setIsSendingConfig(false);
    if (success) {
      alert('✅ ' + t('alerts.configSuccess') + message);
      setIsCalibrating(true);
    } else {
      alert('❌ ' + t('alerts.configFailed') + message);
    }
  });

  // Handle calibration complete
  onCalibrationComplete((regionId: string, baselineCount: number) => {
    setIsCalibrating(false);
    setCalibrationProgress({ current: 0, total: 40 });
    setIsDetecting(true);  // Enter detection mode

    // Send projection config if not 'none'
    if (projectionMode !== 'none') {
      // Use model origin (0,0,0) as radial center
      sendProjectionConfig('', projectionMode, { x: 0, y: 0, z: 0 });
    }

    alert(t('alerts.calibrationComplete', { regionId, baselineCount }));
  });

  // Handle calibration progress
  onCalibrationProgress((_regionId: string, current: number, total: number) => {
    setCalibrationProgress({ current, total });
  });

  // Handle server ready - request saved config
  onServerReady(() => {
    console.log('Server ready, requesting saved config...');
    requestSavedConfig();
  });

  // Handle saved config response
  onSavedConfig((hasConfig: boolean, regionConfig: any, hasCalibration: boolean, calibrationData: any) => {
    // 如果正在发送配置或正在校准，忽略saved_config消息
    if (isSendingConfig || isCalibrating) {
      console.log('Ignoring saved_config because sending config or calibrating');
      return;
    }

    if (hasConfig && regionConfig) {
      console.log('Received saved config:', regionConfig);

      // 恢复投影模式
      if (regionConfig.projection_mode) {
        setProjectionMode(regionConfig.projection_mode as ProjectionMode);
        console.log('Restored projection mode:', regionConfig.projection_mode);
      }

      // 恢复孤立体素过滤阈值
      if (regionConfig.min_neighbor_voxels !== undefined) {
        setMinNeighborVoxels(regionConfig.min_neighbor_voxels);
        console.log('Restored min_neighbor_voxels:', regionConfig.min_neighbor_voxels);
      }

      if (hasCalibration) {
        console.log('Has calibration data:', calibrationData);
        setIsDetecting(true);  // Already calibrated, enter detection mode
        alert('✅ ' + t('alerts.loadedHistoryConfig'));
      } else {
        alert('📦 ' + t('alerts.loadedConfigNeedCalibration'));
      }
    } else {
      console.log('No saved config found');
    }
  });

  // Handle clear calibration acknowledgment
  onClearCalibrationAck((success: boolean, message: string) => {
    if (success) {
      setIsDetecting(false);
      setIsCalibrating(false);
      setCalibrationProgress({ current: 0, total: 40 });
      alert('🗑️ ' + t('alerts.calibrationCleared'));
    } else {
      alert('❌ ' + t('alerts.clearCalibrationFailed') + ' ' + message);
    }
  });

  // Request saved config when connected
  useEffect(() => {
    if (status.connected) {
      // Small delay to ensure server is ready
      const timer = setTimeout(() => {
        requestSavedConfig();
      }, 500);
      return () => clearTimeout(timer);
    }
  }, [status.connected, requestSavedConfig]);

  const handleSendConfig = () => {
    setIsSendingConfig(true);

    // 根据区域类型发送不同的配置
    if (regionType === 'box') {
      // 立方体模式：直接发送 regions
      sendRegionConfig(regions, projectionMode, minNeighborVoxels);
    } else {
      // 模型模式：发送mesh数据（任意形状检测）
      if (modelStatus.meshData) {
        // 应用用户变换到顶点数据
        const transformedVertices = applyTransformToVertices(
          modelStatus.meshData.vertices,
          modelTransform
        );

        // 如果有交互面数据，也应用变换
        let transformedInteractiveVertices: number[] | undefined;
        if (modelStatus.interactiveMeshData) {
          transformedInteractiveVertices = applyTransformToVertices(
            modelStatus.interactiveMeshData.vertices,
            modelTransform
          );
        }

        const meshRegion: DetectionRegion = {
          id: `model_region_${Date.now()}`,
          name: modelStatus.modelName || 'Model Region',
          enabled: true,
          shapes: [{
            type: 'mesh',
            vertices: transformedVertices,  // 使用变换后的顶点
            indices: modelStatus.meshData.indices,
            // 交互面数据（用于投影计算）
            interactiveVertices: transformedInteractiveVertices,
            interactiveIndices: modelStatus.interactiveMeshData?.indices
          } as any]  // 扩展Shape类型
        };
        console.log('[App] Sending transformed mesh data:',
          transformedVertices.length / 3, 'vertices,',
          modelStatus.meshData.indices.length / 3, 'triangles',
          'transform:', modelTransform);
        if (transformedInteractiveVertices) {
          console.log('[App] Including interactive surface:',
            transformedInteractiveVertices.length / 3, 'vertices,',
            modelStatus.interactiveMeshData?.indices.length! / 3, 'triangles');
        }
        sendRegionConfig([meshRegion], projectionMode, minNeighborVoxels);
      } else {
        console.error('[App] No mesh data available');
        setIsSendingConfig(false);
        alert(t('alerts.noMeshData'));
      }
    }
  };

  // 模拟模式下的检测处理
  // 直接调用 mockData.startCalibration()，由模拟后端管理校准和检测状态
  const handleStartSimulationDetection = () => {
    if (!simulationEnabled || !mockData.isRunning) return;
    mockData.startCalibration();
  };

  return (
    <div className="app">
      {/* 连接状态浮动显示 */}
      <div className="floating-status">
        {simulationEnabled ? (
          // 模拟模式下显示模拟状态
          <span className={`status-indicator ${mockData.isRunning ? 'connected' : 'disconnected'}`} style={{ background: 'rgba(255, 165, 0, 0.9)' }}>
            {mockData.isRunning ? '🎬 ' + t('simulation.running') : '○ ' + t('simulation.stopped')}
          </span>
        ) : (
          // 真实连接模式下显示连接状态
          <>
            <span className={`status-indicator ${status.connected ? 'connected' : 'disconnected'}`}>
              {status.connected ? '● ' + t('common.connected') : '○ ' + t('common.disconnected')}
            </span>
            {status.reconnecting && <span className="reconnecting">{t('common.reconnecting')}</span>}
          </>
        )}
      </div>

      {/* 3D编辑器控制面板 */}
      <div className="editor-panel">
        <h3 style={{ margin: '0 0 10px 0', color: '#00ff00', fontSize: '14px' }}>🎮 {t('editor.title')}</h3>

        {/* 区域类型选择 */}
        <div style={{ marginBottom: '10px' }}>
          <div style={{ color: '#888', fontSize: '11px', marginBottom: '5px' }}>{t('editor.regionType')}</div>
          <div style={{ display: 'flex', gap: '4px' }}>
            <button
              onClick={() => {
                setRegionType('box');
                handleRemoveModel();
              }}
              style={{
                flex: 1,
                padding: '8px',
                borderRadius: '4px',
                border: regionType === 'box' ? '2px solid #00ff00' : '1px solid #666',
                background: regionType === 'box' ? 'rgba(0, 255, 0, 0.2)' : 'rgba(50, 50, 50, 0.8)',
                color: regionType === 'box' ? '#00ff00' : '#888',
                cursor: 'pointer',
                fontSize: '12px',
                fontWeight: regionType === 'box' ? 'bold' : 'normal'
              }}
            >
              {t('editor.cube')}
            </button>
            <button
              onClick={() => {
                setRegionType('model');
                setRegions([]);
                setSelectedRegionIndex(null);
                setSelectedFace(null);
              }}
              style={{
                flex: 1,
                padding: '8px',
                borderRadius: '4px',
                border: regionType === 'model' ? '2px solid #ffff00' : '1px solid #666',
                background: regionType === 'model' ? 'rgba(255, 255, 0, 0.2)' : 'rgba(50, 50, 50, 0.8)',
                color: regionType === 'model' ? '#ffff00' : '#888',
                cursor: 'pointer',
                fontSize: '12px',
                fontWeight: regionType === 'model' ? 'bold' : 'normal'
              }}
            >
              {t('editor.importModel')}
            </button>
          </div>
        </div>

        {/* 立方体模式 */}
        {regionType === 'box' && (
          <>
            <div style={{ color: '#888', fontSize: '12px', marginBottom: '8px' }}>
              {t('editor.detectionRegions', { count: regions.length })}
            </div>
            <button
              onClick={() => {
                const newRegion: DetectionRegion = {
                  id: `region_${Date.now()}`,
                  name: `Region ${regions.length + 1}`,
                  enabled: true,
                  shapes: [{
                    type: 'box',
                    center: { x: 0, y: 0, z: 0.5 },
                    size: { x: 1.0, y: 1.0, z: 1.0 }
                  }]
                };
                setRegions([...regions, newRegion]);
              }}
              disabled={isSendingConfig}
              style={{
                width: '100%',
                padding: '8px',
                background: '#4CAF50',
                color: '#fff',
                border: 'none',
                borderRadius: '4px',
                cursor: isSendingConfig ? 'not-allowed' : 'pointer',
                fontWeight: 'bold',
                fontSize: '12px',
                marginBottom: '10px'
              }}
            >
              ➕ {t('editor.addCube')}
            </button>
          </>
        )}

        {/* 模型导入模式 */}
        {regionType === 'model' && (
          <>
            {/* 隐藏的文件输入 */}
            <input
              ref={fileInputRef}
              type="file"
              accept=".glb,.gltf"
              style={{ display: 'none' }}
              onChange={handleFileSelect}
            />

            {/* 导入按钮 */}
            {!modelStatus.loaded && !modelStatus.loading && (
              <button
                onClick={() => fileInputRef.current?.click()}
                style={{
                  width: '100%',
                  padding: '10px',
                  background: '#ffff00',
                  color: '#000',
                  border: 'none',
                  borderRadius: '4px',
                  cursor: 'pointer',
                  fontWeight: 'bold',
                  fontSize: '12px',
                  marginBottom: '10px'
                }}
              >
                📁 {t('model.importGlb')}
              </button>
            )}

            {/* 加载中 */}
            {modelStatus.loading && (
              <div style={{ color: '#ffff00', textAlign: 'center', padding: '10px' }}>
                ⏳ {t('model.loading')}
              </div>
            )}

            {/* 已加载 - 显示信息 */}
            {modelStatus.loaded && (
              <div style={{
                background: 'rgba(255, 255, 0, 0.1)',
                padding: '10px',
                borderRadius: '4px',
                marginBottom: '10px'
              }}>
                <div style={{ color: '#ffff00', fontWeight: 'bold', marginBottom: '5px', fontSize: '12px' }}>
                  ✓ {modelStatus.modelName}
                </div>
                <div style={{ fontSize: '11px', color: '#ff6600' }}>
                  {t('model.interactiveFaces', { count: modelStatus.interactiveFaceCount })}
                </div>
                <div style={{ fontSize: '11px', color: '#888' }}>
                  {t('model.totalFaces', { count: modelStatus.totalFaceCount })}
                </div>

                {/* 警告信息 */}
                {modelStatus.error && (
                  <div style={{
                    background: 'rgba(255, 100, 0, 0.2)',
                    padding: '6px',
                    borderRadius: '4px',
                    marginTop: '8px',
                    fontSize: '10px',
                    color: '#ff6600',
                    lineHeight: '1.4'
                  }}>
                    ⚠️ {modelStatus.error}
                  </div>
                )}

                {/* 移除按钮 */}
                <button
                  onClick={handleRemoveModel}
                  style={{
                    width: '100%',
                    padding: '6px',
                    marginTop: '8px',
                    background: 'transparent',
                    color: '#ff4444',
                    border: '1px solid #ff4444',
                    borderRadius: '4px',
                    cursor: 'pointer',
                    fontSize: '11px'
                  }}
                >
                  🗑️ {t('model.removeModel')}
                </button>
              </div>
            )}

            {/* 错误信息（加载失败） */}
            {!modelStatus.loaded && !modelStatus.loading && modelStatus.error && (
              <div style={{
                background: 'rgba(255, 0, 0, 0.2)',
                padding: '8px',
                borderRadius: '4px',
                marginBottom: '10px',
                fontSize: '11px',
                color: '#ff4444',
                lineHeight: '1.4'
              }}>
                ❌ {modelStatus.error}
              </div>
            )}

            {/* 提示 */}
            {!modelStatus.loaded && !modelStatus.loading && !modelStatus.error && (
              <div style={{ fontSize: '10px', color: '#666', lineHeight: '1.4', marginBottom: '10px' }}>
                {t('model.supportedFormats')}<br/>
                {t('model.interactiveMaterialHint')}
              </div>
            )}
          </>
        )}

        <div style={{ marginTop: '10px', marginBottom: '5px', color: '#ff0', fontSize: '12px', fontWeight: 'bold' }}>
          {t('editor.transformMode')}
        </div>
        <div style={{ display: 'flex', gap: '4px', marginBottom: '8px' }}>
          {(['translate', 'rotate', 'scale'] as const).map((mode) => (
            <button
              key={mode}
              onClick={() => setTransformMode(mode)}
              style={{
                flex: 1,
                padding: '6px',
                borderRadius: '4px',
                border: transformMode === mode ? '2px solid #ff0' : '1px solid #666',
                background: transformMode === mode ? 'rgba(255, 255, 0, 0.2)' : 'rgba(50, 50, 50, 0.8)',
                color: transformMode === mode ? '#ff0' : '#fff',
                cursor: 'pointer',
                fontSize: '10px',
                fontWeight: transformMode === mode ? 'bold' : 'normal'
              }}
            >
              {mode === 'translate' ? t('editor.translate') : mode === 'rotate' ? t('editor.rotate') : t('editor.scale')}
            </button>
          ))}
        </div>
        <button
          onClick={() => setFaceSelectionMode(!faceSelectionMode)}
          disabled={regionType === 'model'}
          style={{
            width: '100%',
            padding: '8px',
            background: regionType === 'model' ? '#444' : (faceSelectionMode ? '#FF5722' : '#666'),
            color: '#fff',
            border: 'none',
            borderRadius: '4px',
            cursor: regionType === 'model' ? 'not-allowed' : 'pointer',
            fontWeight: 'bold',
            fontSize: '12px',
            marginBottom: '8px'
          }}
        >
          {faceSelectionMode ? '🔴 ' + t('editor.faceSelectionOn') : '⚪ ' + t('editor.faceSelectionOff')}
        </button>
        <div style={{ color: '#888', fontSize: '10px', marginBottom: '8px' }}>
          {regionType === 'model'
            ? t('editor.modelModeAutoDetect')
            : (selectedFace ? t('editor.selectedFace', { face: selectedFace }) : t('editor.noFaceSelected'))}
        </div>
        <button
          onClick={() => {
            if (regionType === 'box' && selectedRegionIndex !== null) {
              const newRegions = regions.filter((_, idx) => idx !== selectedRegionIndex);
              setRegions(newRegions);
              setSelectedRegionIndex(null);
              setSelectedFace(null);
            } else if (regionType === 'model') {
              handleRemoveModel();
            }
          }}
          disabled={regionType === 'box' ? selectedRegionIndex === null : !modelStatus.loaded}
          style={{
            width: '100%',
            padding: '8px',
            background: (regionType === 'box' ? selectedRegionIndex !== null : modelStatus.loaded) ? '#f44336' : '#444',
            color: '#fff',
            border: 'none',
            borderRadius: '4px',
            cursor: (regionType === 'box' ? selectedRegionIndex !== null : modelStatus.loaded) ? 'pointer' : 'not-allowed',
            fontWeight: 'bold',
            fontSize: '12px'
          }}
        >
          🗑️ {regionType === 'box' ? t('editor.deleteSelectedCube') : t('editor.deleteModel')}
        </button>
      </div>

      <div className="main-layout">
        {/* 左侧控制栏 */}
        <aside className="sidebar">
          <div className="sidebar-header" style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between' }}>
            <h1 style={{ margin: 0 }}>🚀 {t('app.title')}</h1>
            <button
              onClick={() => i18n.changeLanguage(i18n.language === 'en' ? 'zh' : 'en')}
              style={{
                padding: '4px 10px',
                background: 'rgba(100, 100, 100, 0.8)',
                color: '#fff',
                border: '1px solid #666',
                borderRadius: '4px',
                cursor: 'pointer',
                fontSize: '12px',
                fontWeight: 'bold'
              }}
            >
              {i18n.language === 'en' ? '中' : 'EN'}
            </button>
          </div>

          <div className="sidebar-content">
          {/* 数据源选择（包含所有连接/模拟设置） */}
          <section className="control-panel" style={{ background: 'rgba(100, 100, 100, 0.2)' }}>
            <h2>📡 {t('dataSource.title')}</h2>
            <div style={{ display: 'flex', flexDirection: 'column', gap: '8px' }}>
              {/* 真实连接选项 */}
              <label style={{
                display: 'flex',
                alignItems: 'center',
                gap: '10px',
                padding: '10px',
                background: !simulationEnabled ? 'rgba(76, 175, 80, 0.2)' : 'rgba(50, 50, 50, 0.5)',
                border: !simulationEnabled ? '2px solid #4CAF50' : '1px solid #444',
                borderRadius: '6px',
                cursor: 'pointer',
                transition: 'all 0.2s'
              }}>
                <input
                  type="radio"
                  name="dataSource"
                  checked={!simulationEnabled}
                  onChange={() => {
                    if (simulationEnabled) {
                      mockData.stop();
                      setSimulationEnabled(false);
                    }
                  }}
                  style={{ width: '18px', height: '18px', accentColor: '#4CAF50' }}
                />
                <div style={{ flex: 1 }}>
                  <div style={{ fontWeight: 'bold', color: !simulationEnabled ? '#4CAF50' : '#888' }}>
                    🔌 {t('dataSource.realConnection')}
                  </div>
                  <div style={{ fontSize: '10px', color: '#666', marginTop: '2px' }}>
                    {status.connected ? '● ' + t('common.connected') : '○ ' + t('common.disconnected')}
                  </div>
                </div>
              </label>

              {/* 真实连接设置（展开在选项下方） */}
              {!simulationEnabled && (
                <div style={{
                  marginLeft: '28px',
                  padding: '10px',
                  background: 'rgba(76, 175, 80, 0.1)',
                  borderRadius: '4px',
                  borderLeft: '3px solid #4CAF50'
                }}>
                  <div className="control-group" style={{ marginBottom: '8px' }}>
                    <label htmlFor="ws-url" style={{ fontSize: '11px', color: '#888' }}>{t('connection.wsAddress')}</label>
                    <input
                      id="ws-url"
                      type="text"
                      value={wsUrl}
                      onChange={(e) => setWsUrl(e.target.value)}
                      placeholder="ws://localhost:8080"
                      disabled={status.connected}
                      style={{ fontSize: '11px', padding: '6px' }}
                    />
                  </div>
                  <div className="control-group" style={{ marginBottom: '8px' }}>
                    <label htmlFor="lidar-mode" style={{ fontSize: '11px', color: '#888' }}>{t('connection.lidarMode')}</label>
                    <select
                      id="lidar-mode"
                      value={selectedLidarMode}
                      onChange={(e) => {
                        const mode = e.target.value as LidarConnectionMode;
                        setSelectedLidarMode(mode);
                        sendConnectionMode(mode);
                      }}
                      disabled={!status.connected}
                      style={{ fontSize: '11px', padding: '6px' }}
                    >
                      <option value="auto">{t('connection.modes.auto')}</option>
                      <option value="udp">{t('connection.modes.udp')}</option>
                      <option value="serial">{t('connection.modes.serial')}</option>
                    </select>
                  </div>
                  <div className={`lidar-status ${lidarStatus.status}`} style={{ fontSize: '11px' }}>
                    <span className="status-dot"></span>
                    <span className="status-text">
                      {lidarStatus.status === 'connected_udp' && '✓ ' + t('connection.status.connectedUdp')}
                      {lidarStatus.status === 'connected_serial' && '✓ ' + t('connection.status.connectedSerial')}
                      {lidarStatus.status === 'connecting_udp' && '⏳ ' + t('connection.status.connectingUdp')}
                      {lidarStatus.status === 'connecting_serial' && '⏳ ' + t('connection.status.connectingSerial')}
                      {lidarStatus.status === 'disconnected' && '○ ' + t('connection.status.disconnected')}
                      {lidarStatus.status === 'failed' && '✗ ' + t('connection.status.failed') + (lidarStatus.error ? ': ' + lidarStatus.error : '')}
                    </span>
                  </div>
                </div>
              )}

              {/* 模拟模式选项 */}
              <label style={{
                display: 'flex',
                alignItems: 'center',
                gap: '10px',
                padding: '10px',
                background: simulationEnabled ? 'rgba(255, 165, 0, 0.2)' : 'rgba(50, 50, 50, 0.5)',
                border: simulationEnabled ? '2px solid #ff9800' : '1px solid #444',
                borderRadius: '6px',
                cursor: 'pointer',
                transition: 'all 0.2s'
              }}>
                <input
                  type="radio"
                  name="dataSource"
                  checked={simulationEnabled}
                  onChange={() => {
                    if (!simulationEnabled) {
                      setSimulationEnabled(true);
                      mockData.start();
                    }
                  }}
                  style={{ width: '18px', height: '18px', accentColor: '#ff9800' }}
                />
                <div style={{ flex: 1 }}>
                  <div style={{ fontWeight: 'bold', color: simulationEnabled ? '#ff9800' : '#888' }}>
                    🎬 {t('dataSource.simulation')}
                  </div>
                  <div style={{ fontSize: '10px', color: '#666', marginTop: '2px' }}>
                    {mockData.isRunning ? '● ' + t('simulation.running') : '○ ' + t('simulation.stopped')}
                  </div>
                </div>
              </label>

              {/* 模拟模式设置（展开在选项下方） */}
              {simulationEnabled && (
                <div style={{
                  marginLeft: '28px',
                  padding: '10px',
                  background: 'rgba(255, 165, 0, 0.1)',
                  borderRadius: '4px',
                  borderLeft: '3px solid #ff9800'
                }}>
                  <div className="control-group" style={{ marginBottom: '8px' }}>
                    <label style={{ fontSize: '11px', color: '#888' }}>{t('simulation.scenario')}</label>
                    <select
                      value={simulationScenario}
                      onChange={(e) => setSimulationScenario(e.target.value as MockScenario)}
                      style={{
                        width: '100%',
                        padding: '6px',
                        borderRadius: '4px',
                        border: '1px solid #444',
                        background: '#222',
                        color: '#fff',
                        fontSize: '11px'
                      }}
                    >
                      <option value="empty">{t('simulation.scenarios.empty')}</option>
                      <option value="walking">{t('simulation.scenarios.walking')}</option>
                      <option value="multiple">{t('simulation.scenarios.multiple')}</option>
                      <option value="loitering">{t('simulation.scenarios.loitering')}</option>
                      <option value="searching">{t('simulation.scenarios.searching')}</option>
                      <option value="waiting">{t('simulation.scenarios.waiting')}</option>
                      <option value="suspicious">{t('simulation.scenarios.suspicious')}</option>
                      <option value="meeting">{t('simulation.scenarios.meeting')}</option>
                    </select>
                  </div>
                  <div className="control-group" style={{ marginBottom: '8px' }}>
                    <label style={{ fontSize: '11px', color: '#888' }}>{t('simulation.fps')}: {simulationFps}</label>
                    <input
                      type="range"
                      min="5"
                      max="30"
                      value={simulationFps}
                      onChange={(e) => setSimulationFps(parseInt(e.target.value))}
                      style={{ width: '100%' }}
                    />
                  </div>
                  <p style={{ fontSize: '9px', color: '#666', margin: '5px 0 0 0', lineHeight: '1.3' }}>
                    💡 {t('simulation.hint')}
                  </p>
                </div>
              )}
            </div>
          </section>

          <section className="control-panel">
            <h2>🎯 {t('detection.title')}</h2>
            {regionType === 'box' ? (
              <>
                <div className="stat-item">
                  <span className="stat-label">{t('detection.detectionRegions')}</span>
                  <span className="stat-value">{regions.length}</span>
                </div>
                <div className="stat-item">
                  <span className="stat-label">{t('detection.enabledRegions')}</span>
                  <span className="stat-value">{regions.filter(r => r.enabled).length}</span>
                </div>
                <div className="stat-item">
                  <span className="stat-label">{t('detection.totalCubes')}</span>
                  <span className="stat-value">{regions.reduce((sum, r) => sum + r.shapes.length, 0)}</span>
                </div>
              </>
            ) : (
              <>
                <div className="stat-item">
                  <span className="stat-label">{t('detection.modelStatus')}</span>
                  <span className="stat-value" style={{ color: modelStatus.loaded ? '#4CAF50' : '#888' }}>
                    {modelStatus.loaded ? t('model.loaded') : t('model.notLoaded')}
                  </span>
                </div>
                <div className="stat-item">
                  <span className="stat-label">{t('detection.interactiveFaces')}</span>
                  <span className="stat-value" style={{ color: modelStatus.interactiveFaceCount > 0 ? '#ff6600' : '#888' }}>
                    {t('model.interactiveFaces', { count: modelStatus.interactiveFaceCount })}
                  </span>
                </div>
              </>
            )}

            {/* 投影模式选择 */}
            <div className="control-group" style={{ marginTop: '15px' }}>
              <label htmlFor="projection-mode">
                {t('detection.projectionMode')} {isDetecting && <span style={{ color: '#4CAF50' }}>{t('detection.realTimeEffect')}</span>}
              </label>
              <select
                id="projection-mode"
                value={projectionMode}
                onChange={(e) => {
                  const mode = e.target.value as ProjectionMode;
                  setProjectionMode(mode);
                  // If already detecting, send the config immediately
                  if (isDetecting) {
                    sendProjectionConfig('', mode, { x: 0, y: 0, z: 0 });
                  }
                }}
                style={{
                  width: '100%',
                  padding: '8px',
                  borderRadius: '4px',
                  border: '1px solid #444',
                  background: '#222',
                  color: '#fff',
                  fontSize: '12px'
                }}
              >
                <option value="none">{t('detection.projectionModes.none')}</option>
                <option value="radial_full">{t('detection.projectionModes.radialFull')}</option>
                <option value="radial_horizontal">{t('detection.projectionModes.radialHorizontal')}</option>
                <option value="plane_xoy">{t('detection.projectionModes.planeXoy')}</option>
                <option value="plane_yoz">{t('detection.projectionModes.planeYoz')}</option>
                <option value="plane_xoz">{t('detection.projectionModes.planeXoz')}</option>
              </select>
              <p style={{ fontSize: '10px', color: '#666', marginTop: '5px', lineHeight: '1.4' }}>
                {projectionMode === 'none' && t('detection.projectionDescriptions.none')}
                {projectionMode === 'radial_full' && t('detection.projectionDescriptions.radialFull')}
                {projectionMode === 'radial_horizontal' && t('detection.projectionDescriptions.radialHorizontal')}
                {projectionMode === 'plane_xoy' && t('detection.projectionDescriptions.planeXoy')}
                {projectionMode === 'plane_yoz' && t('detection.projectionDescriptions.planeYoz')}
                {projectionMode === 'plane_xoz' && t('detection.projectionDescriptions.planeXoz')}
              </p>
            </div>

            {/* 孤立体素过滤 */}
            <div style={{ marginBottom: '15px' }}>
              <label htmlFor="min-neighbor-voxels" style={{ display: 'block', marginBottom: '5px', fontSize: '12px' }}>
                {t('detection.isolatedVoxelFilter')} {isDetecting && <span style={{ color: '#4CAF50' }}>{t('detection.realTimeEffect')}</span>}
              </label>
              <input
                id="min-neighbor-voxels"
                type="number"
                min="0"
                max="26"
                value={minNeighborVoxels}
                onChange={(e) => {
                  const newValue = Math.max(0, Math.min(26, parseInt(e.target.value) || 0));
                  setMinNeighborVoxels(newValue);
                  // 如果已在检测模式，实时发送更新
                  if (isDetecting && status.connected) {
                    sendDetectionParams(newValue);
                  }
                }}
                style={{
                  width: '100%',
                  padding: '8px',
                  background: '#333',
                  color: '#fff',
                  border: '1px solid #555',
                  borderRadius: '4px',
                  fontSize: '12px'
                }}
              />
              <p style={{ fontSize: '10px', color: '#666', marginTop: '5px', lineHeight: '1.4' }}>
                {t('detection.isolatedVoxelHint')}
              </p>
            </div>

            {/* 模拟模式下显示"开始检测"，真实模式下显示"发送配置" */}
            {simulationEnabled ? (
              <button
                onClick={handleStartSimulationDetection}
                disabled={
                  activeIsCalibrating ||
                  activeIsDetecting ||
                  !mockData.isRunning ||
                  (regionType === 'box'
                    ? (regions.length === 0 || !selectedFace)
                    : (!modelStatus.loaded || !modelStatus.meshData))
                }
                style={{
                  width: '100%',
                  padding: '12px',
                  marginTop: '15px',
                  background: (activeIsCalibrating || activeIsDetecting || !mockData.isRunning ||
                    (regionType === 'box'
                      ? (regions.length === 0 || !selectedFace)
                      : (!modelStatus.loaded || !modelStatus.meshData)))
                    ? '#666'
                    : '#ff9800',
                  color: '#fff',
                  border: 'none',
                  borderRadius: '4px',
                  cursor: (activeIsCalibrating || activeIsDetecting || !mockData.isRunning ||
                    (regionType === 'box'
                      ? (regions.length === 0 || !selectedFace)
                      : (!modelStatus.loaded || !modelStatus.meshData)))
                    ? 'not-allowed'
                    : 'pointer',
                  fontSize: '14px',
                  fontWeight: 'bold'
                }}
              >
                {activeIsCalibrating ? '⏳ ' + t('calibration.calibrating') : '🎬 ' + t('detection.startDetection')}
              </button>
            ) : (
              <button
                onClick={handleSendConfig}
                disabled={
                  isSendingConfig ||
                  !status.connected ||
                  (regionType === 'box'
                    ? (regions.length === 0 || !selectedFace)
                    : (!modelStatus.loaded || !modelStatus.meshData))
                }
                style={{
                  width: '100%',
                  padding: '12px',
                  marginTop: '15px',
                  background: isSendingConfig ? '#666' : (
                    status.connected && (
                      regionType === 'box'
                        ? (regions.length > 0 && selectedFace)
                        : (modelStatus.loaded && modelStatus.meshData)
                    ) ? '#4CAF50' : '#666'
                  ),
                  color: '#fff',
                  border: 'none',
                  borderRadius: '4px',
                  cursor: (
                    isSendingConfig ||
                    !status.connected ||
                    (regionType === 'box'
                      ? (regions.length === 0 || !selectedFace)
                      : (!modelStatus.loaded || !modelStatus.meshData))
                  ) ? 'not-allowed' : 'pointer',
                  fontSize: '14px',
                  fontWeight: 'bold'
                }}
              >
                {isSendingConfig ? '⏳ ' + t('detection.sending') : '🚀 ' + t('detection.sendConfig')}
              </button>
            )}

            {/* 清除校准数据按钮 */}
            {activeIsDetecting && (
              <button
                onClick={() => {
                  if (window.confirm(t('detection.clearCalibrationConfirm'))) {
                    if (simulationEnabled) {
                      // 模拟模式下调用模拟后端的 stopDetection
                      mockData.stopDetection();
                    } else {
                      // 真实模式下调用后端清除
                      clearCalibration();
                    }
                  }
                }}
                style={{
                  width: '100%',
                  padding: '10px',
                  marginTop: '10px',
                  background: '#dc3545',
                  color: 'white',
                  border: 'none',
                  borderRadius: '4px',
                  cursor: 'pointer',
                  fontSize: '14px'
                }}
              >
                🗑️ {t('detection.clearCalibration')}
              </button>
            )}

            <p style={{
              fontSize: '12px',
              color: '#888',
              marginTop: '10px',
              lineHeight: '1.4'
            }}>
              {regionType === 'box'
                ? '💡 ' + t('detection.cubeHint')
                : '💡 ' + t('detection.modelHint')}
            </p>
          </section>

          <IntrusionAlerts events={intrusionEvents} maxEvents={10} />

          {/* Gemini AI 行为分析面板 */}
          <GeminiInsights
            enabled={geminiEnabled}
            onToggle={setGeminiEnabled}
            insight={geminiInsights.insight}
            insightHistory={geminiInsights.insightHistory}
            isAnalyzing={geminiInsights.isAnalyzing}
            eventSequence={geminiInsights.getEventSequence()}
            onOpenSettings={() => setShowGeminiSettings(true)}
            isConnected={geminiInsights.isConnected}
            error={geminiInsights.error}
          />

          <section className="data-panel">
            <h2>{t('pointCloud.title')}</h2>
            {activeMessage ? (
              <div className="data-info">
                <div className="info-item">
                  <span className="info-label">{t('pointCloud.frameId')}</span>
                  <span className="info-value">{activeMessage.frame_id}</span>
                </div>
                <div className="info-item">
                  <span className="info-label">{t('pointCloud.timestamp')}</span>
                  <span className="info-value">{activeMessage.timestamp.toFixed(3)}</span>
                </div>
                <div className="info-item">
                  <span className="info-label">{t('pointCloud.pointCount')}</span>
                  <span className="info-value">{activeMessage.point_count}</span>
                </div>
                <div className="info-item">
                  <span className="info-label">{t('pointCloud.ringCount')}</span>
                  <span className="info-value">{activeMessage.ring_num}</span>
                </div>
                <div className="info-item">
                  <span className="info-label">{t('pointCloud.sampleRate')}</span>
                  <span className="info-value">{(activeMessage.sample_rate * 100).toFixed(0)}%</span>
                </div>

                <h3 style={{ marginTop: '15px' }}>{t('pointCloud.samplePoints')}</h3>
                <div className="points-preview">
                  {activeMessage.points.slice(0, 5).map((point, idx) => (
                    <div key={idx} className="point-item">
                      <small>
                        #{idx + 1}: ({point.x.toFixed(3)}, {point.y.toFixed(3)}, {point.z.toFixed(3)})
                        <br />
                        {t('pointCloud.intensity')}: {point.intensity.toFixed(2)}, {t('pointCloud.ring')}: {point.ring}
                      </small>
                    </div>
                  ))}
                </div>
              </div>
            ) : (
              <p className="no-data">{t('pointCloud.waitingData')}</p>
            )}
          </section>
          </div>
        </aside>

        {/* 右侧Canvas区域 */}
        <section className="viewer-container">
          {(status.connected && latestMessage) || (simulationEnabled && activeMessage) ? (
            <PointCloudViewer
              latestMessage={activeMessage!}
              pointCount={activeStatistics.pointCount}
              fps={activeStatistics.fps}
              totalFrames={activeStatistics.totalFrames}
              dataRate={activeStatistics.dataRate}
              regions={regions}
              onRegionsChange={setRegions}
              transformMode={transformMode}
              selectedFace={selectedFace}
              faceSelectionMode={faceSelectionMode}
              onFaceSelect={(regionId: string, faceName: string) => {
                setSelectedFace(faceName)
                sendPlaneConfig(regionId, [])
              }}
              onRegionSelect={(regionIndex: number) => {
                setSelectedRegionIndex(regionIndex)
              }}
              modelUrl={modelUrl}
              onModelStatusChange={setModelStatus}
              onModelTransformChange={(transform) => {
                setModelTransform({
                  position: { x: transform.position.x, y: transform.position.y, z: transform.position.z },
                  rotation: { x: transform.rotation.x, y: transform.rotation.y, z: transform.rotation.z },
                  scale: { x: transform.scale.x, y: transform.scale.y, z: transform.scale.z }
                })
              }}
              initialModelTransform={modelTransform}
              isDetecting={activeIsDetecting}
              projectionMode={projectionMode}
              dataSourceKey={simulationEnabled ? 'simulation' : 'realtime'}
            />
          ) : (
            <div className="viewer-placeholder">
              <div className="placeholder-content">
                <h2>🎨 {t('viewer.title')}</h2>
                <p style={{ color: '#ff6b6b' }}>⚠️ {t('viewer.waitingBackend')}</p>
                <p style={{ fontSize: '14px', color: '#888', marginTop: '10px' }}>
                  {t('viewer.ensureBackend')}
                </p>
                <p style={{ fontSize: '14px', color: '#ff9800', marginTop: '15px' }}>
                  💡 {t('simulation.hint')}
                </p>
              </div>
            </div>
          )}
        </section>
      </div>

      {/* Calibration overlay */}
      {activeIsCalibrating && (
        <div style={{
          position: 'fixed',
          top: 0,
          left: 0,
          right: 0,
          bottom: 0,
          background: 'rgba(0, 0, 0, 0.8)',
          display: 'flex',
          alignItems: 'center',
          justifyContent: 'center',
          zIndex: 9999
        }}>
          <div style={{
            background: 'rgba(50, 50, 50, 0.95)',
            padding: '40px 60px',
            borderRadius: '12px',
            border: '2px solid #00ff00',
            textAlign: 'center'
          }}>
            <div style={{
              fontSize: '24px',
              color: '#00ff00',
              fontWeight: 'bold',
              marginBottom: '20px'
            }}>
              🔄 {t('calibration.calibrating')}
            </div>
            {/* 进度条 */}
            <div style={{
              width: '300px',
              height: '20px',
              background: 'rgba(0, 0, 0, 0.5)',
              borderRadius: '10px',
              overflow: 'hidden',
              marginBottom: '15px'
            }}>
              <div style={{
                width: `${(activeCalibrationProgress.current / activeCalibrationProgress.total) * 100}%`,
                height: '100%',
                background: 'linear-gradient(90deg, #00ff00, #00cc00)',
                transition: 'width 0.3s ease'
              }} />
            </div>
            <div style={{
              fontSize: '18px',
              color: '#00ff00',
              marginBottom: '15px'
            }}>
              {t('calibration.progress', { current: activeCalibrationProgress.current, total: activeCalibrationProgress.total })}
              {activeCalibrationProgress.current < activeCalibrationProgress.total / 2 ? ' ' + t('calibration.phase1') : ' ' + t('calibration.phase2')}
            </div>
            <div style={{
              fontSize: '14px',
              color: '#888',
              lineHeight: '1.6'
            }}>
              {t('calibration.collectingData')}<br />
              {t('calibration.keepAreaClear')}<br />
              {t('calibration.autoNotify')}
            </div>
          </div>
        </div>
      )}

      {/* Gemini Settings Modal */}
      {showGeminiSettings && (
        <GeminiSettings
          provider={geminiInsights.provider}
          onProviderChange={geminiInsights.setProvider}
          onClose={() => setShowGeminiSettings(false)}
          onTestConnection={geminiInsights.testConnection}
          onFetchModels={geminiInsights.fetchModels}
          isConnected={geminiInsights.isConnected}
        />
      )}
    </div>
  );
}

export default App;
