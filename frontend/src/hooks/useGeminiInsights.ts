/**
 * RadarSense - Gemini Insights React Hook
 *
 * 管理事件令牌生成和 AI 分析的 React Hook
 */

import { useState, useCallback, useRef, useEffect } from 'react'
import { AIService, loadAIConfig, saveAIConfig } from '../services/aiService'
import { EventTokenizer } from '../services/eventTokenizer'
import type { PointCloudMessage } from '../types/lidar'
import type {
  AIProvider,
  GeminiInsight,
  EventSequence,
  EventToken
} from '../types/eventTokens'

export interface UseGeminiInsightsOptions {
  enabled: boolean
  callInterval?: number
}

export interface UseGeminiInsightsReturn {
  // 状态
  insight: GeminiInsight | null
  insightHistory: GeminiInsight[]
  isAnalyzing: boolean
  error: string | null
  provider: AIProvider | null
  isConnected: boolean

  // 事件数据
  eventSequence: EventSequence | null
  lastToken: EventToken | null

  // 方法
  processFrame: (message: PointCloudMessage, intrusionEvents?: any[]) => Promise<void>
  clearHistory: () => void
  setProvider: (provider: AIProvider) => Promise<{ success: boolean; message: string }>
  testConnection: () => Promise<{ success: boolean; message: string }>
  getEventSequence: () => EventSequence | null
  fetchModels: () => Promise<{ success: boolean; models: string[]; message?: string }>
}

export function useGeminiInsights(
  options: UseGeminiInsightsOptions
): UseGeminiInsightsReturn {
  // 状态
  const [insight, setInsight] = useState<GeminiInsight | null>(null)
  const [insightHistory, setInsightHistory] = useState<GeminiInsight[]>([])
  const [isAnalyzing, setIsAnalyzing] = useState(false)
  const [error, setError] = useState<string | null>(null)
  const [provider, setProviderState] = useState<AIProvider | null>(null)
  const [eventSequence, setEventSequence] = useState<EventSequence | null>(null)
  const [lastToken, setLastToken] = useState<EventToken | null>(null)
  const [isConnected, setIsConnected] = useState(false)

  // Refs
  const tokenizerRef = useRef<EventTokenizer>(new EventTokenizer())
  const serviceRef = useRef<AIService | null>(null)

  // 初始化：加载保存的配置
  useEffect(() => {
    const savedConfig = loadAIConfig()
    if (savedConfig) {
      setProviderState(savedConfig)
      setIsConnected(!!savedConfig.apiKey)
      serviceRef.current = new AIService({
        provider: savedConfig,
        callInterval: options.callInterval ?? 5
      })
    }
  }, [])

  // 更新 AI 提供商配置
  const setProvider = useCallback(async (
    newProvider: AIProvider
  ): Promise<{ success: boolean; message: string }> => {
    try {
      // 保存配置
      saveAIConfig(newProvider)
      setProviderState(newProvider)

      // 更新或创建服务
      if (serviceRef.current) {
        serviceRef.current.updateProvider(newProvider)
      } else {
        serviceRef.current = new AIService({
          provider: newProvider,
          callInterval: options.callInterval ?? 5
        })
      }

      // 检查是否有有效的 API key
      setIsConnected(!!newProvider.apiKey)
      setError(null)
      return { success: true, message: 'Configuration saved' }
    } catch (err) {
      const message = err instanceof Error ? err.message : 'Failed to update provider'
      setError(message)
      setIsConnected(false)
      return { success: false, message }
    }
  }, [options.callInterval])

  // 测试 API 连接
  const testConnection = useCallback(async (): Promise<{ success: boolean; message: string }> => {
    if (!serviceRef.current) {
      return { success: false, message: 'Service not initialized' }
    }

    setIsAnalyzing(true)
    try {
      const result = await serviceRef.current.testConnection()
      setIsConnected(result.success)
      if (!result.success) {
        setError(result.message)
      } else {
        setError(null)
      }
      return result
    } finally {
      setIsAnalyzing(false)
    }
  }, [])

  // 处理帧数据
  const processFrame = useCallback(async (message: PointCloudMessage) => {
    if (!options.enabled || !serviceRef.current) return

    // 生成事件令牌
    const token = tokenizerRef.current.processFrame(message)
    if (token) {
      setLastToken(token)
    }

    // 更新事件序列
    const sequence = tokenizerRef.current.getEventSequence()
    setEventSequence(sequence)

    // 如果有新的重要事件，尝试分析
    const significantEvents = ['ENTER_ZONE', 'EXIT_ZONE', 'PAUSE', 'RESUME']
    if (token && significantEvents.includes(token.type)) {
      setIsAnalyzing(true)

      try {
        const newInsight = await serviceRef.current.analyzeSequence(sequence)

        if (newInsight) {
          setInsight(newInsight)
          setInsightHistory(prev => [newInsight, ...prev].slice(0, 20))
          setError(null)
        }
      } catch (err) {
        setError(err instanceof Error ? err.message : 'Analysis failed')
      } finally {
        setIsAnalyzing(false)
      }
    }
  }, [options.enabled])

  // 清除历史
  const clearHistory = useCallback(() => {
    setInsightHistory([])
    setInsight(null)
    setLastToken(null)
    setEventSequence(null)
    tokenizerRef.current = new EventTokenizer()
  }, [])

  // 获取事件序列
  const getEventSequence = useCallback((): EventSequence | null => {
    return tokenizerRef.current.getEventSequence()
  }, [])

  // 获取可用模型列表
  const fetchModels = useCallback(async (): Promise<{ success: boolean; models: string[]; message?: string }> => {
    if (!serviceRef.current) {
      return { success: false, models: [], message: 'Service not initialized' }
    }
    return serviceRef.current.fetchAvailableModels()
  }, [])

  return {
    insight,
    insightHistory,
    isAnalyzing,
    error,
    provider,
    isConnected,
    eventSequence,
    lastToken,
    processFrame,
    clearHistory,
    setProvider,
    testConnection,
    getEventSequence,
    fetchModels
  }
}
