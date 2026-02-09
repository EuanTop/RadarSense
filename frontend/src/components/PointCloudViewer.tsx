import { useRef, useMemo, useEffect, useState } from 'react'
import { useTranslation } from 'react-i18next'
import { Canvas } from '@react-three/fiber'
import { OrbitControls, Grid, Stats } from '@react-three/drei'
import * as THREE from 'three'
import type { PointCloudMessage } from '../types/lidar'
import type { DetectionRegion, ProjectionMode } from '../types/detection'
import { isPlaneProjection } from '../types/detection'
import { InteractiveRegionEditor } from './InteractiveRegionEditor'
import SpaceModel, { ModelLoadStatus } from './SpaceModel'

// Point Cloud Count 选项（毫秒）
const POINT_CLOUD_COUNT_OPTIONS = {
  '500ms': 500,
  '1s': 1000,
  '2s': 2000,
  '4s': 4000,
} as const

type PointCloudCountOption = keyof typeof POINT_CLOUD_COUNT_OPTIONS

// 自定义点云材质的 Vertex Shader
const vertexShader = `
  attribute float intensity;
  attribute float isIntrusion;  // 入侵标记（0=正常，1=入侵）
  varying vec3 vColor;
  varying float vIntensity;
  varying float vIsIntrusion;

  void main() {
    vIntensity = intensity;
    vIsIntrusion = isIntrusion;

    // 如果是入侵点，使用亮红色
    if (isIntrusion > 0.5) {
      vColor = vec3(1.0, 0.0, 0.0);  // 亮红色
    } else {
      // 计算3D距离（从原点到点的距离）
      float distance = length(position);

      // 根据距离计算颜色 - 实际雷达数据范围约0-3米
      float normalizedDist = clamp(distance / 3.0, 0.0, 1.0);

      vec3 nearColor = vec3(0.0, 0.4, 1.0);   // 蓝色 - 近处
      vec3 midColor = vec3(0.0, 1.0, 0.5);    // 青绿色 - 中间
      vec3 farColor = vec3(1.0, 0.2, 0.0);    // 红色 - 远处

      if (normalizedDist < 0.5) {
        vColor = mix(nearColor, midColor, normalizedDist * 2.0);
      } else {
        vColor = mix(midColor, farColor, (normalizedDist - 0.5) * 2.0);
      }

      // 根据强度调整亮度 - intensity已归一化到0-1
      // 低反射率(0)显示暗60%，高反射率(1)显示亮100%
      vColor *= (0.6 + intensity * 0.4);

      // 根据Z坐标添加高度提示（Z轴约±0.5米范围）
      float heightFactor = (position.z + 0.5) / 1.0;  // 归一化到0-1
      vColor = mix(vColor, vColor * 1.2, clamp(heightFactor * 0.3, 0.0, 0.3));
    }

    vec4 mvPosition = modelViewMatrix * vec4(position, 1.0);

    // 入侵点使用更大的尺寸
    gl_PointSize = isIntrusion > 0.5 ? 6.0 : 3.6;
    gl_Position = projectionMatrix * mvPosition;
  }
`

// Fragment Shader - 圆形点
const fragmentShader = `
  varying vec3 vColor;
  varying float vIntensity;
  varying float vIsIntrusion;

  void main() {
    // 创建圆形点
    vec2 center = gl_PointCoord - vec2(0.5);
    float dist = length(center);
    if (dist > 0.5) discard;

    // 边缘柔化
    float alpha = 1.0 - smoothstep(0.3, 0.5, dist);

    // 入侵点更亮
    vec3 finalColor = vIsIntrusion > 0.5 ? vColor * 1.5 : vColor;

    gl_FragColor = vec4(finalColor, alpha);
  }
`

interface PointCloudProps {
  message: PointCloudMessage | null
  pointCloudCount: PointCloudCountOption
}

interface PointCloudInternalProps extends PointCloudProps {
  onBufferReady?: (ready: boolean) => void
  dataSourceKey?: string
}

function PointCloud({ message, pointCloudCount, onBufferReady, dataSourceKey }: PointCloudInternalProps) {
  const pointsRef = useRef<THREE.Points>(null)

  // Point Cloud Count 缓存配置
  const pointCloudCacheMs = POINT_CLOUD_COUNT_OPTIONS[pointCloudCount]
  const maxPackets = Math.ceil(pointCloudCacheMs / 18)  // 每个packet约18ms

  const packetBufferRef = useRef<Array<{
    positions: Float32Array
    intensities: Float32Array
    intrusionFlags?: Uint8Array
    count: number
    timestamp: number
  }>>([])

  const frameCountRef = useRef(0)
  const firstFrameTimeRef = useRef<number | null>(null)
  const bufferReadyRef = useRef(false)

  // 当 pointCloudCount 或数据源改变时，重置缓冲区状态
  useEffect(() => {
    console.log(`[PointCloud] Resetting buffer state, dataSourceKey: ${dataSourceKey}, pointCloudCount: ${pointCloudCount}`)
    firstFrameTimeRef.current = null
    bufferReadyRef.current = false
    packetBufferRef.current = []
    onBufferReady?.(false)
  }, [pointCloudCount, dataSourceKey, onBufferReady])

  // 使用 useMemo 缓存几何体，避免每帧重建
  const geometry = useMemo(() => {
    const geom = new THREE.BufferGeometry()
    const maxPoints = 70000
    const positions = new Float32Array(maxPoints * 3)
    const intensities = new Float32Array(maxPoints)
    const intrusionFlags = new Float32Array(maxPoints)

    geom.setAttribute('position', new THREE.BufferAttribute(positions, 3))
    geom.setAttribute('intensity', new THREE.BufferAttribute(intensities, 1))
    geom.setAttribute('isIntrusion', new THREE.BufferAttribute(intrusionFlags, 1))

    return geom
  }, [])

  // 自定义 Shader 材质
  const material = useMemo(() => {
    return new THREE.ShaderMaterial({
      vertexShader,
      fragmentShader,
      transparent: true,
      depthWrite: true,
      depthTest: true,
      blending: THREE.NormalBlending,
    })
  }, [])

  // FIFO缓冲更新
  useEffect(() => {
    if (!message || !geometry) return

    const t0 = performance.now()
    const packetBuffer = packetBufferRef.current
    const now = Date.now()

    // 记录第一帧时间
    if (firstFrameTimeRef.current === null) {
      firstFrameTimeRef.current = now
      console.log(`[PointCloud] First frame received, starting buffer fill timer`)
    }

    // 检查缓冲区是否就绪（累积了 80% 的时间）
    const bufferFillTime = now - firstFrameTimeRef.current
    const isReady = bufferFillTime >= pointCloudCacheMs * 0.8
    if (isReady !== bufferReadyRef.current) {
      bufferReadyRef.current = isReady
      console.log(`[PointCloud] Buffer ready changed: ${isReady}, fill time: ${bufferFillTime.toFixed(0)}ms / ${(pointCloudCacheMs * 0.8).toFixed(0)}ms`)
      onBufferReady?.(isReady)
    }

    let pointCount: number
    let positions: Float32Array
    let intensities: Float32Array
    let intrusionFlags: Uint8Array | undefined

    if (message.positions && message.intensities) {
      pointCount = message.point_count
      positions = message.positions
      intensities = message.intensities
      intrusionFlags = message.intrusionFlags
    } else {
      pointCount = message.points.length
      positions = new Float32Array(pointCount * 3)
      intensities = new Float32Array(pointCount)

      for (let i = 0; i < pointCount; i++) {
        const p = message.points[i]
        positions[i * 3] = p.x
        positions[i * 3 + 1] = p.y
        positions[i * 3 + 2] = p.z
        intensities[i] = Math.min(p.intensity / 3.0, 1.0)
      }
    }

    frameCountRef.current++

    if (pointCount === 0) return

    const newPacket = {
      positions,
      intensities,
      intrusionFlags,
      count: pointCount,
      timestamp: now
    }

    packetBuffer.push(newPacket)

    while (packetBuffer.length > maxPackets) {
      packetBuffer.shift()
    }

    while (packetBuffer.length > 0 && (now - packetBuffer[0].timestamp) > pointCloudCacheMs) {
      packetBuffer.shift()
    }

    const gpuPositions = geometry.attributes.position.array as Float32Array
    const gpuIntensities = geometry.attributes.intensity.array as Float32Array
    const gpuIntrusionFlags = geometry.attributes.isIntrusion.array as Float32Array

    let offset = 0
    for (const packet of packetBuffer) {
      if (offset + packet.count > 35000) break
      gpuPositions.set(packet.positions, offset * 3)
      gpuIntensities.set(packet.intensities, offset)

      if (packet.intrusionFlags) {
        for (let i = 0; i < packet.count; i++) {
          gpuIntrusionFlags[offset + i] = packet.intrusionFlags[i]
        }
      } else {
        for (let i = 0; i < packet.count; i++) {
          gpuIntrusionFlags[offset + i] = 0
        }
      }

      offset += packet.count
    }

    const t1 = performance.now()

    geometry.setDrawRange(0, offset)
    geometry.attributes.position.needsUpdate = true
    geometry.attributes.intensity.needsUpdate = true
    geometry.attributes.isIntrusion.needsUpdate = true
    geometry.computeBoundingSphere()

    if (frameCountRef.current % 20 === 0) {
      const oldestTime = packetBuffer.length > 0 ? packetBuffer[0].timestamp : 0
      const timeSpan = now - oldestTime
      console.log(
        `Frame ${frameCountRef.current}: ${pointCount} new pts | ` +
        `Buffer: ${packetBuffer.length}/${maxPackets} packets (${pointCloudCacheMs}ms cache, actual ${timeSpan.toFixed(0)}ms) | ` +
        `Total: ${offset} pts | ${(t1-t0).toFixed(1)}ms`
      )
    }

  }, [message, geometry])

  return (
    <points ref={pointsRef} geometry={geometry} material={material} />
  )
}

// 投影点渲染组件 - 在交互面上显示白色圆形投影点
interface ProjectionPointsProps {
  message: PointCloudMessage | null
  isBufferReady: boolean  // 缓冲区是否就绪
  pointCloudCount: PointCloudCountOption  // 用于计算延迟时间
}

// 投影点的自定义 Shader - 白色圆形
const projectionVertexShader = `
  void main() {
    vec4 mvPosition = modelViewMatrix * vec4(position, 1.0);
    gl_PointSize = 10.0;  // 固定大小
    gl_Position = projectionMatrix * mvPosition;
  }
`

const projectionFragmentShader = `
  void main() {
    // 创建圆形点
    vec2 center = gl_PointCoord - vec2(0.5);
    float dist = length(center);
    if (dist > 0.5) discard;

    // 边缘柔化
    float alpha = 1.0 - smoothstep(0.3, 0.5, dist);

    // 白色
    gl_FragColor = vec4(1.0, 1.0, 1.0, alpha);
  }
`

function ProjectionPoints({ message, isBufferReady, pointCloudCount }: ProjectionPointsProps) {
  const pointsRef = useRef<THREE.Points>(null)
  const frameCountRef = useRef(0)

  // 延迟队列：让投影点显示和点云 FIFO 缓冲同步
  const pointCloudCacheMs = POINT_CLOUD_COUNT_OPTIONS[pointCloudCount]
  const delayMs = pointCloudCacheMs * 0.8
  const projectionQueueRef = useRef<Array<{
    positions: Float32Array | undefined
    timestamp: number
  }>>([])

  // 创建几何体
  const geometry = useMemo(() => {
    const geom = new THREE.BufferGeometry()
    const maxPoints = 5000  // 投影点通常比入侵点少
    const positions = new Float32Array(maxPoints * 3)
    geom.setAttribute('position', new THREE.BufferAttribute(positions, 3))
    return geom
  }, [])

  // 白色圆形点材质 - 使用自定义shader
  const material = useMemo(() => {
    return new THREE.ShaderMaterial({
      vertexShader: projectionVertexShader,
      fragmentShader: projectionFragmentShader,
      transparent: true,
      depthWrite: true,
      depthTest: true,
    })
  }, [])

  // 更新投影点数据
  useEffect(() => {
    if (!geometry) return

    frameCountRef.current++

    // 如果缓冲区未就绪，清空队列和显示
    if (!isBufferReady) {
      projectionQueueRef.current = []
      geometry.setDrawRange(0, 0)
      return
    }

    const now = Date.now()
    const queue = projectionQueueRef.current

    // 添加当前帧数据到队列
    queue.push({
      positions: message?.projectionPositions,
      timestamp: now
    })

    // 移除过期的数据
    while (queue.length > 0 && (now - queue[0].timestamp) > delayMs) {
      queue.shift()
    }

    // 找到延迟后应该显示的数据
    const targetTime = now - delayMs
    let displayPositions: Float32Array | undefined = undefined

    for (const entry of queue) {
      if (entry.timestamp <= targetTime + 100) {
        displayPositions = entry.positions
        break
      }
    }

    // 如果没有延迟足够的数据，不显示
    if (!displayPositions || displayPositions.length === 0) {
      geometry.setDrawRange(0, 0)
      return
    }

    const projectionCount = displayPositions.length / 3

    const positionAttr = geometry.getAttribute('position') as THREE.BufferAttribute
    const positions = positionAttr.array as Float32Array

    // 复制投影点位置
    const copyCount = Math.min(projectionCount, positions.length / 3)
    for (let i = 0; i < copyCount * 3; i++) {
      positions[i] = displayPositions[i]
    }

    positionAttr.needsUpdate = true
    geometry.setDrawRange(0, copyCount)

  }, [message, geometry, isBufferReady, delayMs])

  return (
    <points ref={pointsRef} geometry={geometry} material={material} />
  )
}

// Cluster边界框渲染组件 - 用蓝色线框立方体显示DBSCAN聚类结果
interface ClusterBboxesProps {
  message: PointCloudMessage | null
  pointCloudCount: PointCloudCountOption  // 和点云使用相同的时间窗口
  isBufferReady: boolean  // 缓冲区是否就绪
}

function ClusterBboxes({ message, pointCloudCount, isBufferReady }: ClusterBboxesProps) {
  const groupRef = useRef<THREE.Group>(null)
  const [boxes, setBoxes] = useState<Array<{ min: THREE.Vector3; max: THREE.Vector3 }>>([])

  // 延迟队列：存储带时间戳的边界框数据
  // 目的：让边界框显示和点云 FIFO 缓冲同步
  const pointCloudCacheMs = POINT_CLOUD_COUNT_OPTIONS[pointCloudCount]
  const delayMs = pointCloudCacheMs * 0.8  // 延迟 80%（和 isBufferReady 条件一致）
  const bboxQueueRef = useRef<Array<{
    boxes: Array<{ min: THREE.Vector3; max: THREE.Vector3 }>
    timestamp: number
  }>>([])

  // 更新边界框数据
  useEffect(() => {
    // 如果缓冲区未就绪，清空队列和显示
    if (!isBufferReady) {
      if (bboxQueueRef.current.length > 0 || boxes.length > 0) {
        console.log(`[ClusterBboxes] Buffer not ready, clearing queue and display`)
      }
      bboxQueueRef.current = []
      setBoxes([])
      return
    }

    const now = Date.now()
    const queue = bboxQueueRef.current

    // 解析当前帧的 bbox 数据
    const currentBoxes: Array<{ min: THREE.Vector3; max: THREE.Vector3 }> = []
    if (message?.clusterBboxes && message.clusterBboxes.length > 0) {
      const clusterCount = message.clusterBboxes.length / 6
      for (let i = 0; i < clusterCount; i++) {
        const minX = message.clusterBboxes[i * 6]
        const minY = message.clusterBboxes[i * 6 + 1]
        const minZ = message.clusterBboxes[i * 6 + 2]
        const maxX = message.clusterBboxes[i * 6 + 3]
        const maxY = message.clusterBboxes[i * 6 + 4]
        const maxZ = message.clusterBboxes[i * 6 + 5]

        currentBoxes.push({
          min: new THREE.Vector3(minX, minY, minZ),
          max: new THREE.Vector3(maxX, maxY, maxZ)
        })
      }
    }

    // 添加到延迟队列
    queue.push({ boxes: currentBoxes, timestamp: now })

    // 移除过期的数据（超过延迟时间的）
    while (queue.length > 0 && (now - queue[0].timestamp) > delayMs) {
      queue.shift()
    }

    // 显示队列中最旧的边界框（延迟后的数据）
    // 如果队列为空，显示空
    if (queue.length > 0) {
      // 找到延迟时间刚好达到的数据
      const targetTime = now - delayMs
      let displayBoxes: Array<{ min: THREE.Vector3; max: THREE.Vector3 }> = []

      // 找到最接近目标时间的数据
      for (const entry of queue) {
        if (entry.timestamp <= targetTime + 100) {  // 100ms 容差
          displayBoxes = entry.boxes
          break
        }
      }

      // 如果没有找到延迟足够的数据，不显示任何边界框
      setBoxes(displayBoxes)
    } else {
      setBoxes([])
    }
  }, [message, isBufferReady, delayMs])

  return (
    <group ref={groupRef}>
      {boxes.map((box, index) => {
        const center = new THREE.Vector3().addVectors(box.min, box.max).multiplyScalar(0.5)
        const size = new THREE.Vector3().subVectors(box.max, box.min)

        return (
          <lineSegments key={index} position={center}>
            <edgesGeometry args={[new THREE.BoxGeometry(size.x, size.y, size.z)]} />
            <lineBasicMaterial color="#00aaff" linewidth={2} />
          </lineSegments>
        )
      })}
    </group>
  )
}

// 2D投影面板组件 - 在左下角显示平面投影结果
interface Projection2DPanelProps {
  message: PointCloudMessage | null
  projectionMode: ProjectionMode
  isBufferReady: boolean  // 缓冲区是否就绪
  pointCloudCount: PointCloudCountOption  // 点云缓存时间选项
}

function Projection2DPanel({ message, projectionMode, isBufferReady, pointCloudCount }: Projection2DPanelProps) {
  const canvasRef = useRef<HTMLCanvasElement>(null)
  const panelSize = 250  // 面板大小（像素）
  const padding = 20     // 内边距

  // 延迟队列 - 与点云FIFO缓冲区同步
  const projectionQueueRef = useRef<Array<{
    positions: Float32Array
    timestamp: number
  }>>([])
  const [delayedProjection, setDelayedProjection] = useState<Float32Array | null>(null)

  // 计算延迟时间（与点云缓冲区80%填充时间同步）
  const pointCloudCacheMs = POINT_CLOUD_COUNT_OPTIONS[pointCloudCount]
  const delayMs = pointCloudCacheMs * 0.8

  // 将新数据加入队列，并获取延迟后的数据
  useEffect(() => {
    if (!message?.projectionPositions || message.projectionPositions.length === 0) return

    const now = Date.now()

    // 添加新数据到队列
    projectionQueueRef.current.push({
      positions: new Float32Array(message.projectionPositions),
      timestamp: now
    })

    // 清理过期数据（保留比延迟时间稍长的数据）
    const cutoffTime = now - delayMs - 500
    projectionQueueRef.current = projectionQueueRef.current.filter(item => item.timestamp > cutoffTime)

    // 查找延迟后应该显示的数据
    const targetTime = now - delayMs
    let delayedData: Float32Array | null = null

    for (let i = projectionQueueRef.current.length - 1; i >= 0; i--) {
      if (projectionQueueRef.current[i].timestamp <= targetTime) {
        delayedData = projectionQueueRef.current[i].positions
        break
      }
    }

    setDelayedProjection(delayedData)
  }, [message, delayMs])

  // 获取坐标轴标签
  const { t } = useTranslation()
  const getAxisLabels = () => {
    switch (projectionMode) {
      case 'plane_xoy': return { h: 'X', v: 'Y', title: t('viewer.topView') }
      case 'plane_yoz': return { h: 'Y', v: 'Z', title: t('viewer.frontView') }
      case 'plane_xoz': return { h: 'X', v: 'Z', title: t('viewer.sideView') }
      default: return { h: '', v: '', title: '' }
    }
  }

  useEffect(() => {
    const canvas = canvasRef.current
    if (!canvas) return

    const ctx = canvas.getContext('2d')
    if (!ctx) return

    // 清空画布
    ctx.fillStyle = 'rgba(0, 0, 0, 0.85)'
    ctx.fillRect(0, 0, panelSize, panelSize)

    // 绘制边框
    ctx.strokeStyle = '#444'
    ctx.lineWidth = 1
    ctx.strokeRect(0, 0, panelSize, panelSize)

    const axisLabels = getAxisLabels()

    // 绘制标题
    ctx.fillStyle = '#0f0'
    ctx.font = 'bold 12px sans-serif'
    ctx.textAlign = 'center'
    ctx.fillText(axisLabels.title, panelSize / 2, 15)

    // 绘制坐标轴
    const drawArea = panelSize - padding * 2
    const originX = padding
    const originY = panelSize - padding

    ctx.strokeStyle = '#666'
    ctx.lineWidth = 1
    ctx.beginPath()
    // 水平轴
    ctx.moveTo(originX, originY)
    ctx.lineTo(originX + drawArea, originY)
    // 垂直轴
    ctx.moveTo(originX, originY)
    ctx.lineTo(originX, originY - drawArea)
    ctx.stroke()

    // 轴标签
    ctx.fillStyle = '#888'
    ctx.font = '10px sans-serif'
    ctx.textAlign = 'center'
    ctx.fillText(axisLabels.h, originX + drawArea / 2, panelSize - 5)
    ctx.save()
    ctx.translate(10, originY - drawArea / 2)
    ctx.rotate(-Math.PI / 2)
    ctx.fillText(axisLabels.v, 0, 0)
    ctx.restore()

    // 如果缓冲区未就绪或没有延迟投影数据，显示提示
    if (!isBufferReady || !delayedProjection || delayedProjection.length === 0) {
      ctx.fillStyle = '#666'
      ctx.font = '11px sans-serif'
      ctx.textAlign = 'center'
      ctx.fillText(t('viewer.waitingProjection'), panelSize / 2, panelSize / 2)
      return
    }

    // 后端已归一化投影点到0-1范围，前端直接使用固定范围
    const projectionPositions = delayedProjection
    const projectionCount = projectionPositions.length / 3

    // 收集2D点（后端已归一化，x=u坐标，y=v坐标，z=0）
    const points2D: [number, number][] = []
    for (let i = 0; i < projectionCount; i++) {
      // 后端归一化后：x = 水平坐标(0-1), y = 垂直坐标(0-1), z = 0
      const u = projectionPositions[i * 3]      // 水平坐标 0-1
      const v = projectionPositions[i * 3 + 1]  // 垂直坐标 0-1
      points2D.push([u, v])
    }

    // 使用固定的0-1范围（后端已归一化）
    const _minH = 0, _maxH = 1
    const _minV = 0, _maxV = 1

    // 绘制投影点（直接映射到绘图区域）
    ctx.fillStyle = '#00ff00'
    for (const [h, v] of points2D) {
      const px = originX + h * drawArea
      const py = originY - v * drawArea  // Y轴翻转（屏幕坐标系）
      ctx.beginPath()
      ctx.arc(px, py, 3, 0, Math.PI * 2)
      ctx.fill()
    }

    // 显示点数和坐标范围提示
    ctx.fillStyle = '#888'
    ctx.font = '10px sans-serif'
    ctx.textAlign = 'right'
    ctx.fillText(t('viewer.projectionPoints', { count: projectionCount }), panelSize - 5, panelSize - 5)

  }, [delayedProjection, projectionMode, isBufferReady])

  return (
    <div style={{
      position: 'absolute',
      bottom: '10px',
      left: '10px',
      pointerEvents: 'none'
    }}>
      <canvas
        ref={canvasRef}
        width={panelSize}
        height={panelSize}
        style={{
          borderRadius: '8px',
          boxShadow: '0 2px 10px rgba(0,0,0,0.5)'
        }}
      />
    </div>
  )
}

interface PointCloudViewerProps {
  latestMessage: PointCloudMessage | null
  pointCount: number
  fps: number
  totalFrames: number
  dataRate: number
  regions: DetectionRegion[]
  onRegionsChange: (regions: DetectionRegion[]) => void
  transformMode: 'translate' | 'rotate' | 'scale'
  pointCloudCacheMs?: number
  onFaceSelect?: (regionId: string, faceName: string) => void
  selectedFace?: string | null
  faceSelectionMode?: boolean
  onRegionSelect?: (regionIndex: number) => void
  // 模型相关 props
  modelUrl?: string | null
  onModelStatusChange?: (status: ModelLoadStatus) => void
  onModelTransformChange?: (transform: { position: THREE.Vector3; rotation: THREE.Euler; scale: THREE.Vector3 }) => void
  // 初始模型变换（用于恢复保存的变换）
  initialModelTransform?: {
    position: { x: number; y: number; z: number }
    rotation: { x: number; y: number; z: number }
    scale: { x: number; y: number; z: number }
  }
  // 检测状态
  isDetecting?: boolean
  // 投影模式
  projectionMode?: ProjectionMode
  // 数据源标识（用于在切换数据源时重置缓冲区）
  dataSourceKey?: string
}

export default function PointCloudViewer({
  latestMessage,
  pointCount,
  fps,
  totalFrames,
  dataRate,
  regions,
  onRegionsChange,
  transformMode,
  pointCloudCacheMs: _pointCloudCacheMs = 500,
  onFaceSelect,
  selectedFace,
  faceSelectionMode = false,
  onRegionSelect,
  modelUrl,
  onModelStatusChange,
  onModelTransformChange,
  initialModelTransform,
  isDetecting = false,
  projectionMode = 'none',
  dataSourceKey = 'default'
}: PointCloudViewerProps) {
  const { t } = useTranslation()
  const sceneRef = useRef<THREE.Scene | null>(null)
  const [isEditing, setIsEditing] = useState(false)
  const [pointCloudCount, setPointCloudCount] = useState<PointCloudCountOption>('2s')
  const [modelSelected, setModelSelected] = useState(false)
  const [isBufferReady, setIsBufferReady] = useState(false)

  // 延迟后的运动强度数据（和点云 FIFO 缓冲同步）
  const [delayedMotionData, setDelayedMotionData] = useState<{
    clusterCount: number
    avgMotionIntensity: number
  } | null>(null)

  // 运动强度延迟队列
  const motionQueueRef = useRef<Array<{
    clusterCount: number
    avgMotionIntensity: number
    timestamp: number
  }>>([])

  // 当数据源改变时，重置缓冲区状态
  useEffect(() => {
    setIsBufferReady(false)
    motionQueueRef.current = []
    setDelayedMotionData(null)
  }, [dataSourceKey])

  // 处理运动强度延迟
  const motionDelayCacheMs = POINT_CLOUD_COUNT_OPTIONS[pointCloudCount]
  const delayMs = motionDelayCacheMs * 0.8

  useEffect(() => {
    if (!isBufferReady) {
      motionQueueRef.current = []
      setDelayedMotionData(null)
      return
    }

    const now = Date.now()
    const queue = motionQueueRef.current

    // 添加当前帧数据到队列
    if (latestMessage?.clusterCount !== undefined) {
      queue.push({
        clusterCount: latestMessage.clusterCount,
        avgMotionIntensity: latestMessage.avgMotionIntensity ?? 0,
        timestamp: now
      })
    }

    // 移除过期的数据
    while (queue.length > 0 && (now - queue[0].timestamp) > delayMs) {
      queue.shift()
    }

    // 找到延迟后应该显示的数据
    const targetTime = now - delayMs
    let displayData: { clusterCount: number; avgMotionIntensity: number } | null = null

    for (const entry of queue) {
      if (entry.timestamp <= targetTime + 100) {
        displayData = { clusterCount: entry.clusterCount, avgMotionIntensity: entry.avgMotionIntensity }
        break
      }
    }

    setDelayedMotionData(displayData)
  }, [latestMessage, isBufferReady, delayMs])

  return (
    <div style={{ width: '100%', height: '100%', background: '#000' }}>
      <Canvas
        camera={{ position: [0, -5, 3], fov: 60, up: [0, 0, 1] }}
        gl={{
          antialias: true,
          alpha: false,
          powerPreference: 'high-performance',
          logarithmicDepthBuffer: true
        }}
        onCreated={({ scene }) => {
          sceneRef.current = scene
        }}
      >
        {/* 环境光 */}
        <ambientLight intensity={0.3} />

        {/* 点光源 */}
        <pointLight position={[10, 10, 10]} intensity={0.5} />

        {/* 点云 */}
        <PointCloud message={latestMessage} pointCloudCount={pointCloudCount} onBufferReady={setIsBufferReady} dataSourceKey={dataSourceKey} />

        {/* 投影点（绿色，显示在交互面上） */}
        <ProjectionPoints message={latestMessage} isBufferReady={isBufferReady} pointCloudCount={pointCloudCount} />

        {/* DBSCAN聚类边界框（蓝色线框立方体） */}
        <ClusterBboxes message={latestMessage} pointCloudCount={pointCloudCount} isBufferReady={isBufferReady} />

        {/* 网格地面 - XY平面 */}
        <Grid
          args={[50, 50]}
          cellSize={1}
          cellThickness={0.5}
          cellColor="#3f3f3f"
          sectionSize={5}
          sectionThickness={1}
          sectionColor="#5f5f5f"
          fadeDistance={30}
          fadeStrength={1}
          followCamera={false}
          infiniteGrid={true}
          rotation={[0, 0, 0]}
          position={[0, 0, 0]}
        />

        {/* 坐标轴辅助器 */}
        <axesHelper args={[10]} />

        {/* 参考球体 */}
        <mesh position={[0, 0, 0]}>
          <sphereGeometry args={[0.2, 16, 16]} />
          <meshBasicMaterial color="#ffffff" wireframe />
        </mesh>

        {/* 3D交互式区域编辑器 */}
        <InteractiveRegionEditor
          regions={regions}
          onRegionsChange={onRegionsChange}
          onEditingChange={setIsEditing}
          transformMode={transformMode}
          onFaceSelect={onFaceSelect}
          selectedFace={selectedFace}
          faceSelectionMode={faceSelectionMode}
          onRegionSelect={onRegionSelect}
        />

        {/* 用户导入的空间模型 */}
        {modelUrl && (
          <SpaceModel
            modelUrl={modelUrl}
            selected={modelSelected}
            onSelect={() => setModelSelected(true)}
            onDraggingChange={setIsEditing}
            onLoadStatusChange={onModelStatusChange}
            onTransformChange={(position, rotation, scale) => {
              onModelTransformChange?.({ position, rotation, scale })
            }}
            transformMode={transformMode}
            initialTransform={initialModelTransform}
            isDetecting={isDetecting}
          />
        )}

        {/* 轨道控制器 */}
        <OrbitControls
          enabled={!isEditing}
          enableDamping
          dampingFactor={0.05}
          minDistance={3}
          maxDistance={100}
          target={[0, 0, 0]}
        />

        {/* 性能监控 */}
        <Stats />
      </Canvas>

      {/* 信息面板 */}
      <div style={{
        position: 'absolute',
        top: '10px',
        left: '10px',
        background: 'rgba(0, 0, 0, 0.7)',
        color: '#0f0',
        padding: '10px',
        fontFamily: 'monospace',
        fontSize: '12px',
        borderRadius: '4px',
        pointerEvents: 'none'
      }}>
        <div>{t('stats.fps')} {fps}</div>
        <div>{t('stats.pointCount')} {pointCount.toLocaleString()}</div>
        <div>{t('stats.totalFrames')} {totalFrames.toLocaleString()}</div>
        <div>{t('stats.dataRate')} {dataRate.toFixed(2)} KB/s</div>
        {/* 运动强度显示 - 使用延迟后的数据，和点云同步 */}
        {isDetecting && isBufferReady && delayedMotionData && delayedMotionData.clusterCount > 0 && (
          <div style={{
            marginTop: '8px',
            padding: '8px',
            background: `rgba(255, ${Math.round(255 * (1 - delayedMotionData.avgMotionIntensity))}, 0, 0.3)`,
            borderRadius: '4px',
            border: '1px solid #ff6600'
          }}>
            {/* 聚类数量（人数估计） */}
            <div style={{ color: '#00ccff', fontWeight: 'bold', fontSize: '14px', marginBottom: '4px' }}>
              {t('viewer.detectedPeople', { count: delayedMotionData.clusterCount })}
            </div>
            {/* 人均运动强度 */}
            <div style={{ color: '#ff6600', fontWeight: 'bold', fontSize: '14px' }}>
              {t('viewer.avgMotionIntensity', { value: (delayedMotionData.avgMotionIntensity * 100).toFixed(0) })}
            </div>
            <div style={{
              marginTop: '4px',
              height: '8px',
              background: '#333',
              borderRadius: '4px',
              overflow: 'hidden'
            }}>
              <div style={{
                width: `${delayedMotionData.avgMotionIntensity * 100}%`,
                height: '100%',
                background: `linear-gradient(90deg, #00ff00, #ffff00, #ff0000)`,
                transition: 'width 0.1s ease'
              }} />
            </div>
          </div>
        )}
        <div style={{ marginTop: '8px', color: '#888', fontSize: '10px' }}>
          <div>{t('viewer.colorLegend')}</div>
          <div>{t('viewer.controls')}</div>
        </div>
      </div>

      {/* Point Cloud Count 控制面板 */}
      <div style={{
        position: 'absolute',
        top: '10px',
        right: '10px',
        background: 'rgba(0, 0, 0, 0.8)',
        color: '#fff',
        padding: '15px',
        fontFamily: 'sans-serif',
        fontSize: '14px',
        borderRadius: '8px',
        pointerEvents: 'auto',
        minWidth: '200px'
      }}>
        <div style={{ marginBottom: '10px', fontWeight: 'bold', color: '#0f0' }}>
          {t('viewer.pointCloudCount')}
        </div>
        <div style={{ display: 'flex', flexDirection: 'column', gap: '8px' }}>
          {(Object.keys(POINT_CLOUD_COUNT_OPTIONS) as PointCloudCountOption[]).map((option) => (
            <label
              key={option}
              style={{
                display: 'flex',
                alignItems: 'center',
                cursor: 'pointer',
                padding: '8px',
                borderRadius: '4px',
                background: pointCloudCount === option ? 'rgba(0, 255, 0, 0.2)' : 'transparent',
                border: pointCloudCount === option ? '1px solid #0f0' : '1px solid transparent',
                transition: 'all 0.2s'
              }}
            >
              <input
                type="radio"
                name="pointCloudCount"
                value={option}
                checked={pointCloudCount === option}
                onChange={(e) => setPointCloudCount(e.target.value as PointCloudCountOption)}
                style={{ marginRight: '8px' }}
              />
              <span>{option}</span>
              <span style={{ marginLeft: 'auto', fontSize: '12px', color: '#888' }}>
                ({Math.ceil(POINT_CLOUD_COUNT_OPTIONS[option] / 18)} packets)
              </span>
            </label>
          ))}
        </div>
        <div style={{ marginTop: '10px', fontSize: '11px', color: '#888', lineHeight: '1.4' }}>
          {t('viewer.pointCloudCountHint')}
        </div>
      </div>

      {/* 2D投影面板 - 仅在平面投影模式下显示 */}
      {isPlaneProjection(projectionMode) && (
        <Projection2DPanel
          message={latestMessage}
          projectionMode={projectionMode}
          isBufferReady={isBufferReady}
          pointCloudCount={pointCloudCount}
        />
      )}
    </div>
  )
}
