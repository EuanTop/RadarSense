import { useEffect, useRef } from 'react'
import * as THREE from 'three'
import type { DetectionRegion, Box } from '../types/detection'

interface RegionVisualizerProps {
  regions: DetectionRegion[]
  scene: THREE.Scene
}

export function RegionVisualizer({ regions, scene }: RegionVisualizerProps) {
  const groupRef = useRef<THREE.Group>(new THREE.Group())

  useEffect(() => {
    const group = groupRef.current
    scene.add(group)

    return () => {
      scene.remove(group)
    }
  }, [scene])

  useEffect(() => {
    const group = groupRef.current
    
    // 清除旧的可视化
    while (group.children.length > 0) {
      const child = group.children[0]
      group.remove(child)
      if (child instanceof THREE.Mesh) {
        child.geometry.dispose()
        if (Array.isArray(child.material)) {
          child.material.forEach(m => m.dispose())
        } else {
          child.material.dispose()
        }
      }
    }

    // 为每个区域创建可视化
    regions.forEach((region) => {
      if (!region.enabled) return

      const regionGroup = new THREE.Group()

      region.shapes.forEach((shape) => {
        if (shape.type === 'box') {
          const box = createBoxVisualization(shape)
          regionGroup.add(box)
        }
      })

      group.add(regionGroup)
    })
  }, [regions])

  return null
}

function createBoxVisualization(box: Box): THREE.Group {
  const group = new THREE.Group()

  // 创建边框线（绿色半透明）
  const edgesGeometry = new THREE.BoxGeometry(box.size.x, box.size.y, box.size.z)
  const edges = new THREE.EdgesGeometry(edgesGeometry)
  const lineMaterial = new THREE.LineBasicMaterial({ 
    color: 0x00ff00, 
    linewidth: 2,
    transparent: true,
    opacity: 0.8
  })
  const wireframe = new THREE.LineSegments(edges, lineMaterial)
  wireframe.position.set(box.center.x, box.center.y, box.center.z)
  group.add(wireframe)

  // 创建半透明面（绿色，非常透明）
  const boxGeometry = new THREE.BoxGeometry(box.size.x, box.size.y, box.size.z)
  const boxMaterial = new THREE.MeshBasicMaterial({ 
    color: 0x00ff00, 
    transparent: true, 
    opacity: 0.1,
    side: THREE.DoubleSide
  })
  const mesh = new THREE.Mesh(boxGeometry, boxMaterial)
  mesh.position.set(box.center.x, box.center.y, box.center.z)
  group.add(mesh)

  // 添加标签（区域名）
  // TODO: 可以用TextGeometry或sprite添加文字标签

  return group
}
