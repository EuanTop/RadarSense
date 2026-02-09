import { useRef, useState, useEffect } from 'react'
import { TransformControls } from '@react-three/drei'
import { useFrame } from '@react-three/fiber'
import * as THREE from 'three'
import type { DetectionRegion, Box, Shape } from '../types/detection'

interface InteractiveRegionEditorProps {
  regions: DetectionRegion[]
  onRegionsChange: (regions: DetectionRegion[]) => void
  onEditingChange?: (isEditing: boolean) => void
  transformMode?: 'translate' | 'rotate' | 'scale'
  onFaceSelect?: (regionId: string, faceName: string) => void
  selectedFace?: string | null
  faceSelectionMode?: boolean
  onRegionSelect?: (regionIndex: number) => void
}

interface BoxHandleProps {
  box: Box
  regionId: string
  regionIndex: number
  shapeIndex: number
  onUpdate: (center: { x: number; y: number; z: number }, size: { x: number; y: number; z: number }) => void
  selected: boolean
  onSelect: () => void
  onDraggingChange: (isDragging: boolean) => void
  transformMode: 'translate' | 'rotate' | 'scale'
  onFaceClick?: (regionId: string, faceName: string) => void
  selectedFaceGlobal?: string | null
  faceSelectionMode?: boolean
}

function BoxHandle({ box, regionId, regionIndex: _regionIndex, shapeIndex: _shapeIndex, onUpdate, selected, onSelect, onDraggingChange, transformMode, onFaceClick, selectedFaceGlobal, faceSelectionMode = false }: BoxHandleProps) {
  const meshRef = useRef<THREE.Mesh>(null)
  const [hoveredFace, setHoveredFace] = useState<string | null>(null)
  const [isDragging, setIsDragging] = useState(false)
  const [, forceUpdate] = useState(0)

  // 通知父组件拖动状态变�?
  useEffect(() => {
    onDraggingChange(isDragging)
  }, [isDragging, onDraggingChange])

  // 在拖动时强制重新渲染以更新面的位置
  useFrame(() => {
    if (isDragging) {
      forceUpdate(n => n + 1)
    }
  })

  const handleTransform = () => {
    if (meshRef.current) {
      const newCenter = {
        x: meshRef.current.position.x,
        y: meshRef.current.position.y,
        z: meshRef.current.position.z
      }
      const newSize = {
        x: meshRef.current.scale.x * box.size.x,
        y: meshRef.current.scale.y * box.size.y,
        z: meshRef.current.scale.z * box.size.z
      }
      onUpdate(newCenter, newSize)

      // 重置mesh的scale为[1, 1, 1]，避免累积效应
      meshRef.current.scale.set(1, 1, 1)
    }
  }

  // 获取当前缩放值和旋转值
  const currentScale = meshRef.current ? [
    meshRef.current.scale.x,
    meshRef.current.scale.y,
    meshRef.current.scale.z
  ] : [1, 1, 1]

  const currentRotation = meshRef.current ? [
    meshRef.current.rotation.x,
    meshRef.current.rotation.y,
    meshRef.current.rotation.z
  ] : [0, 0, 0]

  // 计算实际尺寸（考虑当前缩放）
  const actualSize = {
    x: box.size.x * currentScale[0],
    y: box.size.y * currentScale[1],
    z: box.size.z * currentScale[2]
  }

  const faces = [
    { name: 'front', position: [0, actualSize.y/2, 0], rotation: [-Math.PI/2, 0, 0], size: [actualSize.x, actualSize.z] },
    { name: 'back', position: [0, -actualSize.y/2, 0], rotation: [Math.PI/2, 0, 0], size: [actualSize.x, actualSize.z] },
    { name: 'right', position: [actualSize.x/2, 0, 0], rotation: [0, Math.PI/2, 0], size: [actualSize.z, actualSize.y] },
    { name: 'left', position: [-actualSize.x/2, 0, 0], rotation: [0, -Math.PI/2, 0], size: [actualSize.z, actualSize.y] },
    { name: 'top', position: [0, 0, actualSize.z/2], rotation: [0, 0, 0], size: [actualSize.x, actualSize.y] },
    { name: 'bottom', position: [0, 0, -actualSize.z/2], rotation: [Math.PI, 0, 0], size: [actualSize.x, actualSize.y] }
  ]

  return (
    <group>
      {selected && (
        <TransformControls
          object={meshRef.current as any}
          mode={transformMode}
          translationSnap={0.1}
          rotationSnap={Math.PI / 36}
          scaleSnap={0.05}
          onMouseDown={() => setIsDragging(true)}
          onMouseUp={() => {
            setIsDragging(false)
            handleTransform()
          }}
        />
      )}

      <mesh
        ref={meshRef}
        position={[box.center.x, box.center.y, box.center.z]}
        scale={[1, 1, 1]}
        onClick={(e) => {
          e.stopPropagation()
          onSelect()
        }}
      >
        <boxGeometry args={[box.size.x, box.size.y, box.size.z]} />
        <meshBasicMaterial
          color={selected ? '#ffff00' : '#00ff00'}
          transparent
          opacity={0.15}
          side={THREE.DoubleSide}
          depthWrite={false}
        />
      </mesh>

      {/* 边框和面的容器 - 跟随mesh的旋转，不缩放 */}
      <group
        position={[box.center.x, box.center.y, box.center.z]}
        rotation={currentRotation as [number, number, number]}
      >
        {/* 6个可点击的面 */}
        {faces.map((face) => {
          const isSelected = selectedFaceGlobal === face.name
          const offset = 0.01
          const offsetPos = [
            face.position[0] * (1 + offset / Math.abs(face.position[0] || 1)),
            face.position[1] * (1 + offset / Math.abs(face.position[1] || 1)),
            face.position[2] * (1 + offset / Math.abs(face.position[2] || 1))
          ]
          return (
            <mesh
              key={face.name}
              position={offsetPos as [number, number, number]}
              rotation={face.rotation as [number, number, number]}
              onClick={(e) => {
                if (faceSelectionMode) {
                  e.stopPropagation()
                  onFaceClick?.(regionId, face.name)
                }
              }}
              onPointerOver={(e) => {
                if (faceSelectionMode) {
                  e.stopPropagation()
                  setHoveredFace(face.name)
                  document.body.style.cursor = 'pointer'
                }
              }}
              onPointerOut={(e) => {
                if (faceSelectionMode) {
                  e.stopPropagation()
                  setHoveredFace(null)
                  document.body.style.cursor = 'auto'
                }
              }}
            >
              <planeGeometry args={[face.size[0], face.size[1]]} />
              <meshBasicMaterial
                color={isSelected ? '#ffff99' : (hoveredFace === face.name ? '#ff00ff' : '#00ff00')}
                transparent
                opacity={isSelected ? 0.5 : (hoveredFace === face.name ? 0.4 : 0.15)}
                side={THREE.DoubleSide}
                depthTest={false}
              />
            </mesh>
          )
        })}

        {/* 边框 */}
        <lineSegments position={[0, 0, 0]}>
          <edgesGeometry args={[new THREE.BoxGeometry(actualSize.x, actualSize.y, actualSize.z)]} />
          <lineBasicMaterial
            color={selected ? '#ffff00' : '#00ff00'}
            linewidth={selected ? 3 : 2}
          />
        </lineSegments>
      </group>

    </group>
  )
}

export function InteractiveRegionEditor({ regions, onRegionsChange, onEditingChange, transformMode = 'translate', onFaceSelect, selectedFace, faceSelectionMode = false, onRegionSelect }: InteractiveRegionEditorProps) {
  const [selectedRegion, setSelectedRegion] = useState<number | null>(null)
  const [selectedShape, setSelectedShape] = useState<number | null>(null)
  const [isDragging, setIsDragging] = useState(false)

  // 只在拖动时禁用场景旋�?
  useEffect(() => {
    onEditingChange?.(isDragging)
  }, [isDragging, onEditingChange])

  const _addNewRegion = () => {
    // 直接在原点创建新立方�?
    const newBox: Box = {
      type: 'box',
      center: { x: 0, y: 0, z: 0.5 }, // 雷达原点上方0.5�?
      size: { x: 1.0, y: 1.0, z: 1.0 } // 默认1米立方体
    }

    const newShape: Shape = newBox

    const newRegion: DetectionRegion = {
      id: `region_${Date.now()}`,
      name: `Region ${regions.length + 1}`,
      enabled: true,
      shapes: [newShape]
    }

    onRegionsChange([...regions, newRegion])
    setSelectedRegion(regions.length)
    setSelectedShape(0)
  }

  const handleBoxUpdate = (regionIndex: number, shapeIndex: number, center: { x: number; y: number; z: number }, size: { x: number; y: number; z: number }) => {
    const newRegions = [...regions]
    const shape = newRegions[regionIndex].shapes[shapeIndex]
    if (shape.type === 'box') {
      shape.center = center
      shape.size = size
    }
    onRegionsChange(newRegions)
  }

  const _deleteSelected = () => {
    if (selectedRegion === null) return

    if (selectedShape !== null) {
      // 删除选中的shape
      const newRegions = [...regions]
      newRegions[selectedRegion].shapes.splice(selectedShape, 1)
      
      // 如果区域没有shape了，删除整个区域
      if (newRegions[selectedRegion].shapes.length === 0) {
        newRegions.splice(selectedRegion, 1)
        setSelectedRegion(null)
      }
      
      onRegionsChange(newRegions)
      setSelectedShape(null)
    } else {
      // 删除整个区域
      const newRegions = regions.filter((_, idx) => idx !== selectedRegion)
      onRegionsChange(newRegions)
      setSelectedRegion(null)
    }
  }

  const _duplicateSelected = () => {
    if (selectedRegion === null || selectedShape === null) return

    const newRegions = [...regions]
    const originalShape = newRegions[selectedRegion].shapes[selectedShape]
    
    if (originalShape.type === 'box') {
      const duplicatedShape: Shape = {
        type: 'box',
        center: {
          x: originalShape.center.x + 0.5,
          y: originalShape.center.y + 0.5,
          z: originalShape.center.z
        },
        size: { ...originalShape.size }
      }
      newRegions[selectedRegion].shapes.push(duplicatedShape)
      onRegionsChange(newRegions)
      setSelectedShape(newRegions[selectedRegion].shapes.length - 1)
    }
  }

  return (
    <>
      {/* 渲染所有区域的所有形�?*/}
      {regions.map((region, regionIndex) =>
        region.enabled && region.shapes.map((shape, shapeIndex) => {
          if (shape.type === 'box') {
            return (
              <BoxHandle
                key={`${regionIndex}-${shapeIndex}`}
                box={shape}
                regionId={region.id}
                regionIndex={regionIndex}
                shapeIndex={shapeIndex}
                selected={selectedRegion === regionIndex && selectedShape === shapeIndex}
                onSelect={() => {
                  setSelectedRegion(regionIndex)
                  setSelectedShape(shapeIndex)
                  onRegionSelect?.(regionIndex)
                }}
                onUpdate={(center, size) => handleBoxUpdate(regionIndex, shapeIndex, center, size)}
                onDraggingChange={setIsDragging}
                transformMode={transformMode}
                onFaceClick={onFaceSelect}
                selectedFaceGlobal={selectedFace}
                faceSelectionMode={faceSelectionMode}
              />
            )
          }
          return null
        })
      )}
    </>
  )
}
