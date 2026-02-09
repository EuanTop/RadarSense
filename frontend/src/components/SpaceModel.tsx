/**
 * SpaceModel - 加载GLB模型并识别interactive_surface材质
 *
 * 功能：
 * 1. 用户手动导入GLB模型
 * 2. 自动识别 "interactive_surface" 材质的面
 * 3. 支持移动、旋转、缩放（和立方体区域一样）
 * 4. 统一渲染样式：半透明黄色 + 交互面强调色
 * 5. 友好的错误提示
 */

import { useRef, useState, useEffect, useMemo } from 'react'
import { useThree } from '@react-three/fiber'
import { TransformControls } from '@react-three/drei'
import { GLTFLoader } from 'three/examples/jsm/loaders/GLTFLoader.js'
import * as THREE from 'three'

// 模型加载状态
export interface ModelLoadStatus {
  loaded: boolean
  loading: boolean
  error: string | null
  interactiveFaceCount: number
  totalFaceCount: number
  modelName: string | null
  // 整个模型的mesh数据（用于发送给后端做任意形状检测）
  meshData?: {
    vertices: number[]  // 扁平化的顶点数组 [x0,y0,z0, x1,y1,z1, ...]
    indices: number[]   // 面索引数组（每3个构成一个三角形）
  }
  // 整个模型的包围盒（世界坐标）- 用于快速剔除
  modelBoundingBox?: {
    min: { x: number; y: number; z: number }
    max: { x: number; y: number; z: number }
    center: { x: number; y: number; z: number }
    size: { x: number; y: number; z: number }
  }
  // 交互面的包围盒（世界坐标）- 用于点投影计算
  interactiveBoundingBox?: {
    min: { x: number; y: number; z: number }
    max: { x: number; y: number; z: number }
    center: { x: number; y: number; z: number }
    size: { x: number; y: number; z: number }
  }
  // 交互面的mesh数据（用于投影计算）
  interactiveMeshData?: {
    vertices: number[]  // 扁平化的顶点数组 [x0,y0,z0, x1,y1,z1, ...]
    indices: number[]   // 面索引数组（每3个构成一个三角形）
  }
}

// 模型边缘线组件 - 显示模型的实际边缘而不是包围盒
function ModelEdges({ scene, color }: { scene: THREE.Group; color: number }) {
  const edgesRef = useRef<THREE.Group>(null)

  const edgeLines = useMemo(() => {
    const lines: THREE.LineSegments[] = []

    scene.traverse((child) => {
      if (child instanceof THREE.Mesh && child.geometry) {
        const edges = new THREE.EdgesGeometry(child.geometry, 30) // 30度阈值
        const line = new THREE.LineSegments(
          edges,
          new THREE.LineBasicMaterial({ color, linewidth: 1 })
        )
        // 复制mesh的变换
        line.position.copy(child.position)
        line.rotation.copy(child.rotation)
        line.scale.copy(child.scale)
        line.matrixAutoUpdate = true
        lines.push(line)
      }
    })

    return lines
  }, [scene, color])

  return (
    <group ref={edgesRef}>
      {edgeLines.map((line, index) => (
        <primitive key={index} object={line} />
      ))}
    </group>
  )
}

interface SpaceModelProps {
  modelUrl: string | null  // null表示未加载
  selected: boolean
  onSelect: () => void
  onTransformChange?: (position: THREE.Vector3, rotation: THREE.Euler, scale: THREE.Vector3) => void
  onDraggingChange?: (isDragging: boolean) => void
  onLoadStatusChange?: (status: ModelLoadStatus) => void
  transformMode: 'translate' | 'rotate' | 'scale'
  // 初始变换（用于恢复保存的变换）
  initialTransform?: {
    position: { x: number; y: number; z: number }
    rotation: { x: number; y: number; z: number }
    scale: { x: number; y: number; z: number }
  }
  // 样式配置 - 和立方体保持一致
  baseColor?: number        // 基础颜色（非交互面）
  interactiveColor?: number // 交互面颜色
  baseOpacity?: number
  interactiveOpacity?: number
  // 检测状态 - 检测时更透明
  isDetecting?: boolean
}

export function SpaceModel({
  modelUrl,
  selected,
  onSelect,
  onTransformChange,
  onDraggingChange,
  onLoadStatusChange,
  transformMode,
  initialTransform,
  baseColor = 0xffff00,        // 黄色（和立方体一致）
  interactiveColor = 0xff6600, // 橙红色（交互面强调）
  baseOpacity = 0.15,
  interactiveOpacity = 0.5,
  isDetecting = false
}: SpaceModelProps) {
  const groupRef = useRef<THREE.Group>(null)
  const [scene, setScene] = useState<THREE.Group | null>(null)
  const [isDragging, setIsDragging] = useState(false)
  const [initialTransformApplied, setInitialTransformApplied] = useState(false)
  const [loadStatus, setLoadStatus] = useState<ModelLoadStatus>({
    loaded: false,
    loading: false,
    error: null,
    interactiveFaceCount: 0,
    totalFaceCount: 0,
    modelName: null
  })

  const { gl: _gl } = useThree()

  // 应用初始变换（用于恢复保存的变换）
  useEffect(() => {
    if (!groupRef.current || !scene || !initialTransform || initialTransformApplied) return

    // 应用保存的变换
    groupRef.current.position.set(
      initialTransform.position.x,
      initialTransform.position.y,
      initialTransform.position.z
    )
    groupRef.current.rotation.set(
      initialTransform.rotation.x,
      initialTransform.rotation.y,
      initialTransform.rotation.z
    )
    groupRef.current.scale.set(
      initialTransform.scale.x,
      initialTransform.scale.y,
      initialTransform.scale.z
    )

    setInitialTransformApplied(true)
    console.log('[SpaceModel] Applied initial transform:', initialTransform)

    // 通知父组件变换已应用
    onTransformChange?.(
      groupRef.current.position.clone(),
      groupRef.current.rotation.clone(),
      groupRef.current.scale.clone()
    )
  }, [scene, initialTransform, initialTransformApplied, onTransformChange])

  // 当模型URL改变时，重置initialTransformApplied
  useEffect(() => {
    setInitialTransformApplied(false)
  }, [modelUrl])

  // 加载模型
  useEffect(() => {
    if (!modelUrl) {
      setScene(null)
      setLoadStatus({
        loaded: false,
        loading: false,
        error: null,
        interactiveFaceCount: 0,
        totalFaceCount: 0,
        modelName: null
      })
      return
    }

    const loader = new GLTFLoader()

    setLoadStatus(prev => ({ ...prev, loading: true, error: null }))

    loader.load(
      modelUrl,
      (gltf) => {
        console.log('[SpaceModel] Model loaded successfully')

        // 分析模型
        let interactiveFaceCount = 0
        let totalFaceCount = 0
        let hasInteractiveMaterial = false
        const materialNames: string[] = []

        // 用于计算整个模型的包围盒（检测区域）
        const modelBoundingBox = new THREE.Box3()

        // 用于计算交互面包围盒（点投影用）
        const interactiveBoundingBox = new THREE.Box3()
        let hasInteractiveGeometry = false

        // 用于提取mesh数据（发送给后端）- 提取整个模型（用于封闭空间内外判断）
        const allVertices: number[] = []
        const allIndices: number[] = []
        let vertexOffset = 0

        // 用于提取交互面mesh数据（用于投影计算）
        const interactiveVertices: number[] = []
        const interactiveIndices: number[] = []
        let interactiveVertexOffset = 0

        // 克隆场景
        const clonedScene = gltf.scene.clone()

        // 计算整个模型的包围盒
        modelBoundingBox.setFromObject(clonedScene)
        console.log('[SpaceModel] Model bounding box:', modelBoundingBox)

        // 提取整个模型的mesh数据（世界坐标）- 用于封闭空间内外判断
        clonedScene.traverse((child) => {
          if (child instanceof THREE.Mesh) {
            const geometry = child.geometry
            const positionAttr = geometry.attributes.position

            // 获取世界变换矩阵
            child.updateMatrixWorld(true)
            const worldMatrix = child.matrixWorld

            // 提取所有顶点（不区分材质）
            const localVertexCount = positionAttr.count
            for (let i = 0; i < localVertexCount; i++) {
              const vertex = new THREE.Vector3(
                positionAttr.getX(i),
                positionAttr.getY(i),
                positionAttr.getZ(i)
              )
              vertex.applyMatrix4(worldMatrix)
              allVertices.push(vertex.x, vertex.y, vertex.z)
            }

            // 提取面索引
            if (geometry.index) {
              const indexArray = geometry.index.array
              for (let i = 0; i < indexArray.length; i++) {
                allIndices.push(indexArray[i] + vertexOffset)
              }
            } else {
              for (let i = 0; i < localVertexCount; i++) {
                allIndices.push(i + vertexOffset)
              }
            }

            vertexOffset += localVertexCount
          }
        })

        console.log('[SpaceModel] Extracted ENTIRE model mesh data:', allVertices.length / 3, 'vertices,', allIndices.length / 3, 'triangles')

        clonedScene.traverse((child) => {
          if (child instanceof THREE.Mesh) {
            const geometry = child.geometry

            // 计算总面数
            if (geometry.index) {
              totalFaceCount += geometry.index.count / 3
            } else {
              totalFaceCount += geometry.attributes.position.count / 3
            }

            // 处理材质
            const materials = Array.isArray(child.material)
              ? child.material
              : [child.material]

            materials.forEach((mat, matIndex) => {
              if (mat.name && !materialNames.includes(mat.name)) {
                materialNames.push(mat.name)
              }

              const isInteractive = mat.name?.toLowerCase().includes('interactive')
              console.log('[SpaceModel] Material:', mat.name, 'isInteractive:', isInteractive)

              if (isInteractive) {
                hasInteractiveMaterial = true

                // 计算交互面的包围盒
                geometry.computeBoundingBox()
                if (geometry.boundingBox) {
                  // 将局部包围盒转换为世界坐标
                  const worldBox = geometry.boundingBox.clone()
                  worldBox.applyMatrix4(child.matrixWorld)
                  interactiveBoundingBox.union(worldBox)
                  hasInteractiveGeometry = true
                }

                // 提取交互面的顶点和索引数据
                const positionAttr = geometry.attributes.position
                child.updateMatrixWorld(true)
                const worldMatrix = child.matrixWorld
                const localVertexCount = positionAttr.count

                // 提取顶点（世界坐标）
                for (let i = 0; i < localVertexCount; i++) {
                  const vertex = new THREE.Vector3(
                    positionAttr.getX(i),
                    positionAttr.getY(i),
                    positionAttr.getZ(i)
                  )
                  vertex.applyMatrix4(worldMatrix)
                  interactiveVertices.push(vertex.x, vertex.y, vertex.z)
                }

                // 提取面索引
                if (geometry.index) {
                  const indexArray = geometry.index.array
                  for (let i = 0; i < indexArray.length; i++) {
                    interactiveIndices.push(indexArray[i] + interactiveVertexOffset)
                  }
                } else {
                  for (let i = 0; i < localVertexCount; i++) {
                    interactiveIndices.push(i + interactiveVertexOffset)
                  }
                }
                interactiveVertexOffset += localVertexCount

                // 计算交互面数量
                if (Array.isArray(child.material) && geometry.groups) {
                  geometry.groups.forEach((group: { materialIndex?: number; count: number }) => {
                    if (group.materialIndex === matIndex) {
                      interactiveFaceCount += group.count / 3
                    }
                  })
                } else {
                  if (geometry.index) {
                    interactiveFaceCount += geometry.index.count / 3
                  } else {
                    interactiveFaceCount += geometry.attributes.position.count / 3
                  }
                }
              }
            })

            // 替换材质
            if (Array.isArray(child.material)) {
              child.material = child.material.map((mat) => {
                const isInteractive = mat.name?.toLowerCase().includes('interactive')
                return new THREE.MeshBasicMaterial({
                  color: isInteractive ? interactiveColor : baseColor,
                  transparent: true,
                  opacity: isInteractive ? interactiveOpacity : baseOpacity,
                  side: THREE.DoubleSide,
                  depthWrite: false
                })
              })
            } else {
              const mat = child.material as THREE.Material
              const isInteractive = mat.name?.toLowerCase().includes('interactive')
              child.material = new THREE.MeshBasicMaterial({
                color: isInteractive ? interactiveColor : baseColor,
                transparent: true,
                opacity: isInteractive ? interactiveOpacity : baseOpacity,
                side: THREE.DoubleSide,
                depthWrite: false
              })
            }
          }
        })

        // 检查是否有交互面材质
        let error: string | null = null
        if (!hasInteractiveMaterial) {
          error = `未找到交互面材质。请在Blender中将交互面的材质命名为包含"interactive"的名称。\n当前材质: ${materialNames.join(', ') || '无'}`
          console.warn('[SpaceModel]', error)
        }

        const newStatus: ModelLoadStatus = {
          loaded: true,
          loading: false,
          error,
          interactiveFaceCount: Math.round(interactiveFaceCount),
          totalFaceCount: Math.round(totalFaceCount),
          modelName: modelUrl.split('/').pop() || 'model',
          // mesh数据 - 用于发送给后端做任意形状检测
          meshData: allVertices.length > 0 ? {
            vertices: allVertices,
            indices: allIndices
          } : undefined,
          // 整个模型的包围盒 - 用于快速剔除
          modelBoundingBox: !modelBoundingBox.isEmpty() ? (() => {
            const center = new THREE.Vector3()
            const size = new THREE.Vector3()
            modelBoundingBox.getCenter(center)
            modelBoundingBox.getSize(size)
            console.log('[SpaceModel] Model bounding box - center:', center, 'size:', size)
            return {
              min: { x: modelBoundingBox.min.x, y: modelBoundingBox.min.y, z: modelBoundingBox.min.z },
              max: { x: modelBoundingBox.max.x, y: modelBoundingBox.max.y, z: modelBoundingBox.max.z },
              center: { x: center.x, y: center.y, z: center.z },
              size: { x: size.x, y: size.y, z: size.z }
            }
          })() : undefined,
          // 交互面的包围盒 - 用于点投影计算
          interactiveBoundingBox: hasInteractiveGeometry && !interactiveBoundingBox.isEmpty() ? (() => {
            const center = new THREE.Vector3()
            const size = new THREE.Vector3()
            interactiveBoundingBox.getCenter(center)
            interactiveBoundingBox.getSize(size)
            console.log('[SpaceModel] Interactive bounding box - center:', center, 'size:', size)
            return {
              min: { x: interactiveBoundingBox.min.x, y: interactiveBoundingBox.min.y, z: interactiveBoundingBox.min.z },
              max: { x: interactiveBoundingBox.max.x, y: interactiveBoundingBox.max.y, z: interactiveBoundingBox.max.z },
              center: { x: center.x, y: center.y, z: center.z },
              size: { x: size.x, y: size.y, z: size.z }
            }
          })() : undefined,
          // 交互面的mesh数据 - 用于投影计算
          interactiveMeshData: interactiveVertices.length > 0 ? {
            vertices: interactiveVertices,
            indices: interactiveIndices
          } : undefined
        }

        console.log('[SpaceModel] Extracted interactive surface mesh data:',
          interactiveVertices.length / 3, 'vertices,',
          interactiveIndices.length / 3, 'triangles')

        setScene(clonedScene)
        setLoadStatus(newStatus)
        onLoadStatusChange?.(newStatus)

        console.log(`[SpaceModel] 交互面: ${interactiveFaceCount}, 总面数: ${totalFaceCount}`)
      },
      (progress) => {
        // 加载进度
        if (progress.total > 0) {
          const percent = (progress.loaded / progress.total * 100).toFixed(0)
          console.log(`[SpaceModel] Loading: ${percent}%`)
        }
      },
      (error) => {
        console.error('[SpaceModel] Load error:', error)

        let errorMsg = '模型加载失败'
        if (error instanceof Error) {
          if (error.message.includes('404')) {
            errorMsg = '模型文件不存在'
          } else if (error.message.includes('Unexpected token')) {
            errorMsg = '模型格式错误，请确保是有效的GLB/GLTF文件'
          } else {
            errorMsg = error.message
          }
        }

        const newStatus: ModelLoadStatus = {
          loaded: false,
          loading: false,
          error: errorMsg,
          interactiveFaceCount: 0,
          totalFaceCount: 0,
          modelName: null
        }

        setLoadStatus(newStatus)
        onLoadStatusChange?.(newStatus)
      }
    )
  }, [modelUrl, baseColor, interactiveColor, baseOpacity, interactiveOpacity, onLoadStatusChange])

  // 通知拖动状态
  useEffect(() => {
    onDraggingChange?.(isDragging)
  }, [isDragging, onDraggingChange])

  // 更新材质透明度（检测状态变化时）
  useEffect(() => {
    if (!scene) return

    // 检测时更透明：基础面变得几乎不可见，交互面稍微更透明
    const effectiveBaseOpacity = isDetecting ? 0.05 : baseOpacity
    const effectiveInteractiveOpacity = isDetecting ? 0.3 : interactiveOpacity

    scene.traverse((child) => {
      if (child instanceof THREE.Mesh) {
        const materials = Array.isArray(child.material)
          ? child.material
          : [child.material]

        materials.forEach((mat) => {
          if (mat instanceof THREE.MeshBasicMaterial) {
            // 根据颜色判断是否为交互面
            const isInteractive = mat.color.getHex() === interactiveColor
            mat.opacity = isInteractive ? effectiveInteractiveOpacity : effectiveBaseOpacity
          }
        })
      }
    })
  }, [scene, isDetecting, baseOpacity, interactiveOpacity, interactiveColor])

  // 处理变换完成 - 缩放模式下强制均匀缩放
  const handleTransformEnd = () => {
    if (groupRef.current) {
      // 如果是缩放模式，强制均匀缩放（取最大值）
      if (transformMode === 'scale') {
        const scale = groupRef.current.scale
        const maxScale = Math.max(scale.x, scale.y, scale.z)
        groupRef.current.scale.set(maxScale, maxScale, maxScale)
      }

      onTransformChange?.(
        groupRef.current.position.clone(),
        groupRef.current.rotation.clone(),
        groupRef.current.scale.clone()
      )
    }
  }

  if (!scene) return null

  return (
    <group>
      {/* TransformControls - 选中时显示 */}
      {selected && groupRef.current && (
        <TransformControls
          object={groupRef.current}
          mode={transformMode}
          translationSnap={0.1}
          rotationSnap={Math.PI / 36}
          scaleSnap={0.05}
          onMouseDown={() => setIsDragging(true)}
          onMouseUp={() => {
            setIsDragging(false)
            handleTransformEnd()
          }}
        />
      )}

      {/* 模型组 */}
      <group
        ref={groupRef}
        onClick={(e) => {
          e.stopPropagation()
          onSelect()
        }}
      >
        <primitive object={scene} />

        {/* 透明可点击的包围盒 - 用于捕获点击事件 */}
        {loadStatus.modelBoundingBox && (
          <mesh
            position={[
              loadStatus.modelBoundingBox.center.x,
              loadStatus.modelBoundingBox.center.y,
              loadStatus.modelBoundingBox.center.z
            ]}
            onClick={(e) => {
              e.stopPropagation()
              onSelect()
            }}
          >
            <boxGeometry args={[
              loadStatus.modelBoundingBox.size.x + 0.1,
              loadStatus.modelBoundingBox.size.y + 0.1,
              loadStatus.modelBoundingBox.size.z + 0.1
            ]} />
            <meshBasicMaterial transparent opacity={0} depthWrite={false} />
          </mesh>
        )}

        {/* 边框线 - 使用模型实际边缘而不是包围盒 */}
        {scene && (
          <ModelEdges scene={scene} color={selected ? 0xffff00 : 0x888888} />
        )}
      </group>

      {/* 信息标签已移至App.tsx的3D编辑器面板中显示，避免重复 */}
    </group>
  )
}

export default SpaceModel
