import { useState } from 'react'
import type { DetectionRegion, Box } from '../types/detection'
import type { InteractionPlane } from '../types/lidar'

interface PlaneSelectorProps {
  regions: DetectionRegion[]
  onPlaneSelect: (regionId: string, planes: InteractionPlane[]) => void
}

type CubeFace = 'front' | 'back' | 'left' | 'right' | 'top' | 'bottom'

export function PlaneSelector({ regions, onPlaneSelect }: PlaneSelectorProps) {
  const [selectedRegionIndex, setSelectedRegionIndex] = useState<number>(0)
  const [selectedFace, setSelectedFace] = useState<CubeFace>('front')

  const generatePlaneFromFace = (box: Box, face: CubeFace): InteractionPlane => {
    const { center, size } = box
    const cx = center.x, cy = center.y, cz = center.z
    const sx = size.x, sy = size.y, sz = size.z

    const planes: Record<CubeFace, InteractionPlane> = {
      front: {
        id: `plane_${face}_${Date.now()}`,
        name: `Front Face (Y+)`,
        origin: { x: cx - sx/2, y: cy + sy/2, z: cz - sz/2, intensity: 0, ring: 0 },
        u_axis: { x: 1, y: 0, z: 0, intensity: 0, ring: 0 },
        v_axis: { x: 0, y: 0, z: 1, intensity: 0, ring: 0 },
        normal: { x: 0, y: 1, z: 0, intensity: 0, ring: 0 },
        width: sx,
        height: sz
      },
      back: {
        id: `plane_${face}_${Date.now()}`,
        name: `Back Face (Y-)`,
        origin: { x: cx - sx/2, y: cy - sy/2, z: cz - sz/2, intensity: 0, ring: 0 },
        u_axis: { x: 1, y: 0, z: 0, intensity: 0, ring: 0 },
        v_axis: { x: 0, y: 0, z: 1, intensity: 0, ring: 0 },
        normal: { x: 0, y: -1, z: 0, intensity: 0, ring: 0 },
        width: sx,
        height: sz
      },
      left: {
        id: `plane_${face}_${Date.now()}`,
        name: `Left Face (X-)`,
        origin: { x: cx - sx/2, y: cy - sy/2, z: cz - sz/2, intensity: 0, ring: 0 },
        u_axis: { x: 0, y: 1, z: 0, intensity: 0, ring: 0 },
        v_axis: { x: 0, y: 0, z: 1, intensity: 0, ring: 0 },
        normal: { x: -1, y: 0, z: 0, intensity: 0, ring: 0 },
        width: sy,
        height: sz
      },
      right: {
        id: `plane_${face}_${Date.now()}`,
        name: `Right Face (X+)`,
        origin: { x: cx + sx/2, y: cy - sy/2, z: cz - sz/2, intensity: 0, ring: 0 },
        u_axis: { x: 0, y: 1, z: 0, intensity: 0, ring: 0 },
        v_axis: { x: 0, y: 0, z: 1, intensity: 0, ring: 0 },
        normal: { x: 1, y: 0, z: 0, intensity: 0, ring: 0 },
        width: sy,
        height: sz
      },
      top: {
        id: `plane_${face}_${Date.now()}`,
        name: `Top Face (Z+)`,
        origin: { x: cx - sx/2, y: cy - sy/2, z: cz + sz/2, intensity: 0, ring: 0 },
        u_axis: { x: 1, y: 0, z: 0, intensity: 0, ring: 0 },
        v_axis: { x: 0, y: 1, z: 0, intensity: 0, ring: 0 },
        normal: { x: 0, y: 0, z: 1, intensity: 0, ring: 0 },
        width: sx,
        height: sy
      },
      bottom: {
        id: `plane_${face}_${Date.now()}`,
        name: `Bottom Face (Z-)`,
        origin: { x: cx - sx/2, y: cy - sy/2, z: cz - sz/2, intensity: 0, ring: 0 },
        u_axis: { x: 1, y: 0, z: 0, intensity: 0, ring: 0 },
        v_axis: { x: 0, y: 1, z: 0, intensity: 0, ring: 0 },
        normal: { x: 0, y: 0, z: -1, intensity: 0, ring: 0 },
        width: sx,
        height: sy
      }
    }

    return planes[face]
  }

  const handleApply = () => {
    if (regions.length === 0 || !regions[selectedRegionIndex]) return

    const region = regions[selectedRegionIndex]
    if (region.shapes.length === 0 || region.shapes[0].type !== 'box') return

    const box = region.shapes[0] as Box
    const plane = generatePlaneFromFace(box, selectedFace)

    onPlaneSelect(region.id, [plane])
  }

  if (regions.length === 0) {
    return (
      <div style={{
        padding: '15px',
        background: 'rgba(0, 0, 0, 0.8)',
        borderRadius: '8px',
        color: '#888'
      }}>
        <div style={{ fontWeight: 'bold', color: '#ff0', marginBottom: '10px' }}>
          交互面设置
        </div>
        <div style={{ fontSize: '12px' }}>
          请先添加检测区域
        </div>
      </div>
    )
  }

  return (
    <div style={{
      padding: '15px',
      background: 'rgba(0, 0, 0, 0.8)',
      borderRadius: '8px',
      color: '#fff',
      fontSize: '14px'
    }}>
      <div style={{ fontWeight: 'bold', color: '#ff0', marginBottom: '10px' }}>
        交互面设置
      </div>

      <div style={{ marginBottom: '12px' }}>
        <label style={{ display: 'block', marginBottom: '6px', fontSize: '12px', color: '#aaa' }}>
          选择检测区域:
        </label>
        <select
          value={selectedRegionIndex}
          onChange={(e) => setSelectedRegionIndex(Number(e.target.value))}
          style={{
            width: '100%',
            padding: '8px',
            background: '#333',
            color: '#fff',
            border: '1px solid #666',
            borderRadius: '4px',
            fontSize: '12px'
          }}
        >
          {regions.map((region, index) => (
            <option key={region.id} value={index}>
              {region.name}
            </option>
          ))}
        </select>
      </div>

      <div style={{ marginBottom: '12px' }}>
        <label style={{ display: 'block', marginBottom: '6px', fontSize: '12px', color: '#aaa' }}>
          选择立方体面:
        </label>
        <div style={{ display: 'grid', gridTemplateColumns: '1fr 1fr', gap: '6px' }}>
          {(['front', 'back', 'left', 'right', 'top', 'bottom'] as CubeFace[]).map((face) => (
            <button
              key={face}
              onClick={() => setSelectedFace(face)}
              style={{
                padding: '8px',
                background: selectedFace === face ? 'rgba(255, 255, 0, 0.3)' : '#333',
                color: selectedFace === face ? '#ff0' : '#fff',
                border: selectedFace === face ? '2px solid #ff0' : '1px solid #666',
                borderRadius: '4px',
                cursor: 'pointer',
                fontSize: '11px',
                fontWeight: selectedFace === face ? 'bold' : 'normal',
                transition: 'all 0.2s'
              }}
            >
              {face === 'front' ? '前面 (Y+)' :
               face === 'back' ? '后面 (Y-)' :
               face === 'left' ? '左面 (X-)' :
               face === 'right' ? '右面 (X+)' :
               face === 'top' ? '顶面 (Z+)' :
               '底面 (Z-)'}
            </button>
          ))}
        </div>
      </div>

      <button
        onClick={handleApply}
        style={{
          width: '100%',
          padding: '10px',
          background: '#4CAF50',
          color: '#fff',
          border: 'none',
          borderRadius: '4px',
          cursor: 'pointer',
          fontSize: '13px',
          fontWeight: 'bold',
          transition: 'all 0.2s'
        }}
        onMouseOver={(e) => e.currentTarget.style.background = '#45a049'}
        onMouseOut={(e) => e.currentTarget.style.background = '#4CAF50'}
      >
        应用交互面
      </button>

      <div style={{ marginTop: '10px', fontSize: '11px', color: '#888', lineHeight: '1.4' }}>
        选择立方体的一个面作为交互投影面，入侵点将投影到该面上。
      </div>
    </div>
  )
}
