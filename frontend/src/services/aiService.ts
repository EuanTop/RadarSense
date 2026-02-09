/**
 * RadarSense - 统一 AI 服务
 *
 * 支持多种 AI 提供商：
 * - Gemini (官方 Google GenAI SDK)
 * - Custom API (OpenAI 兼容格式，如 packyapi.com)
 */

import { GoogleGenAI } from '@google/genai'
import type {
  AIProvider,
  AIProviderType,
  EventSequence,
  GeminiInsight,
  BehaviorPattern,
  EngagementState,
  SocialRelation
} from '../types/eventTokens'

// AI 服务配置
export interface AIServiceConfig {
  provider: AIProvider
  callInterval: number        // 最小调用间隔（秒）
  minTokensForAnalysis: number // 最小事件数
}

const DEFAULT_CONFIG: Partial<AIServiceConfig> = {
  callInterval: 5,
  minTokensForAnalysis: 3
}

/**
 * 统一 AI 服务类
 */
export class AIService {
  private config: AIServiceConfig
  private geminiClient: GoogleGenAI | null = null
  private lastCallTime: number = 0
  private isProcessing: boolean = false

  constructor(config: Partial<AIServiceConfig> & { provider: AIProvider }) {
    this.config = {
      ...DEFAULT_CONFIG,
      ...config
    } as AIServiceConfig

    // 初始化 Gemini 客户端
    if (this.config.provider.type === 'gemini' && this.config.provider.apiKey) {
      this.geminiClient = new GoogleGenAI({ apiKey: this.config.provider.apiKey })
    }
  }

  /**
   * 更新提供商配置
   */
  updateProvider(provider: AIProvider): void {
    this.config.provider = provider
    if (provider.type === 'gemini' && provider.apiKey) {
      this.geminiClient = new GoogleGenAI({ apiKey: provider.apiKey })
    } else {
      this.geminiClient = null
    }
  }

  /**
   * 分析事件序列
   */
  async analyzeSequence(sequence: EventSequence): Promise<GeminiInsight | null> {
    // 检查是否配置了 API
    if (!this.config.provider.apiKey) {
      console.warn('[AIService] API key not configured')
      return null
    }

    // 速率限制
    const now = Date.now() / 1000
    if (now - this.lastCallTime < this.config.callInterval) {
      return null
    }

    // 最小事件数检查
    if (sequence.tokens.length < this.config.minTokensForAnalysis) {
      return null
    }

    // 防止并发调用
    if (this.isProcessing) {
      return null
    }

    this.isProcessing = true
    this.lastCallTime = now

    try {
      const prompt = this.buildPrompt(sequence)

      let responseText: string

      if (this.config.provider.type === 'gemini') {
        responseText = await this.callGemini(prompt)
      } else {
        responseText = await this.callCustomAPI(prompt)
      }

      return this.parseResponse(responseText)
    } catch (error) {
      console.error('[AIService] Analysis failed:', error)
      return null
    } finally {
      this.isProcessing = false
    }
  }

  /**
   * 测试 API 连接
   */
  async testConnection(): Promise<{ success: boolean; message: string }> {
    try {
      const testPrompt = 'Respond with exactly: {"status": "ok"}'

      if (this.config.provider.type === 'gemini') {
        await this.callGemini(testPrompt)
      } else {
        await this.callCustomAPI(testPrompt)
      }

      return { success: true, message: 'Connection successful' }
    } catch (error) {
      return {
        success: false,
        message: error instanceof Error ? error.message : 'Connection failed'
      }
    }
  }

  /**
   * 获取可用模型列表
   */
  async fetchAvailableModels(): Promise<{ success: boolean; models: string[]; message?: string }> {
    try {
      if (this.config.provider.type === 'gemini') {
        return await this.fetchGeminiModels()
      } else {
        return await this.fetchCustomAPIModels()
      }
    } catch (error) {
      return {
        success: false,
        models: [],
        message: error instanceof Error ? error.message : 'Failed to fetch models'
      }
    }
  }

  /**
   * 获取 Gemini 可用模型
   */
  private async fetchGeminiModels(): Promise<{ success: boolean; models: string[]; message?: string }> {
    if (!this.geminiClient) {
      return { success: false, models: [], message: 'Gemini client not initialized' }
    }

    try {
      const response = await this.geminiClient.models.list()
      const models: string[] = []

      for await (const model of response) {
        // 只保留支持 generateContent 的模型
        if (model.name && model.supportedActions?.includes('generateContent')) {
          // 模型名称格式: models/gemini-xxx，提取 gemini-xxx 部分
          const modelId = model.name.replace('models/', '')
          models.push(modelId)
        }
      }

      // 按名称排序，优先显示最新版本
      models.sort((a, b) => {
        // 优先显示 gemini-3, gemini-2.5, gemini-2.0
        const getPriority = (name: string) => {
          if (name.includes('gemini-3')) return 0
          if (name.includes('gemini-2.5')) return 1
          if (name.includes('gemini-2.0')) return 2
          if (name.includes('gemini-1.5')) return 3
          return 4
        }
        return getPriority(a) - getPriority(b)
      })

      return { success: true, models }
    } catch (error) {
      return {
        success: false,
        models: [],
        message: error instanceof Error ? error.message : 'Failed to fetch Gemini models'
      }
    }
  }

  /**
   * 获取 Custom API 可用模型 (OpenAI 兼容)
   */
  private async fetchCustomAPIModels(): Promise<{ success: boolean; models: string[]; message?: string }> {
    const { baseURL, apiKey } = this.config.provider

    if (!baseURL || !apiKey) {
      return { success: false, models: [], message: 'Base URL or API key not configured' }
    }

    // 构建 /v1/models URL
    const cleanBaseURL = baseURL.endsWith('/') ? baseURL.slice(0, -1) : baseURL
    let modelsURL: string

    if (cleanBaseURL.endsWith('/v1')) {
      modelsURL = `${cleanBaseURL}/models`
    } else if (cleanBaseURL.includes('/v1/')) {
      modelsURL = cleanBaseURL.replace(/\/v1\/.*$/, '/v1/models')
    } else {
      modelsURL = `${cleanBaseURL}/v1/models`
    }

    try {
      const response = await fetch(modelsURL, {
        method: 'GET',
        headers: {
          'Authorization': `Bearer ${apiKey}`,
          'Content-Type': 'application/json'
        }
      })

      if (!response.ok) {
        throw new Error(`API request failed (${response.status})`)
      }

      const data = await response.json()

      // OpenAI 格式: { data: [{ id: "model-name", ... }] }
      if (data.data && Array.isArray(data.data)) {
        const models = data.data
          .map((m: any) => m.id)
          .filter((id: string) => id && typeof id === 'string')
          .sort()

        return { success: true, models }
      }

      return { success: false, models: [], message: 'Invalid response format' }
    } catch (error) {
      return {
        success: false,
        models: [],
        message: error instanceof Error ? error.message : 'Failed to fetch models'
      }
    }
  }

  /**
   * 调用 Gemini API
   */
  private async callGemini(prompt: string): Promise<string> {
    if (!this.geminiClient) {
      throw new Error('Gemini client not initialized')
    }

    const response = await this.geminiClient.models.generateContent({
      model: this.config.provider.selectedModel || 'gemini-3-flash-preview',
      contents: prompt
    })

    return response.text ?? ''
  }

  /**
   * 调用 Custom API (OpenAI 兼容格式)
   */
  private async callCustomAPI(prompt: string): Promise<string> {
    const { baseURL, apiKey, selectedModel, maxTokens, temperature } = this.config.provider

    if (!baseURL) {
      throw new Error('Base URL not configured')
    }

    // 构建完整 URL
    const cleanBaseURL = baseURL.endsWith('/') ? baseURL.slice(0, -1) : baseURL
    let fullURL: string

    if (cleanBaseURL.includes('/v1/chat/completions')) {
      fullURL = cleanBaseURL
    } else if (cleanBaseURL.endsWith('/v1')) {
      fullURL = `${cleanBaseURL}/chat/completions`
    } else {
      fullURL = `${cleanBaseURL}/v1/chat/completions`
    }

    const response = await fetch(fullURL, {
      method: 'POST',
      headers: {
        'Authorization': `Bearer ${apiKey}`,
        'Content-Type': 'application/json'
      },
      body: JSON.stringify({
        model: selectedModel,
        messages: [
          {
            role: 'system',
            content: 'You are analyzing human behavior patterns from a LiDAR security system. Always respond in valid JSON format.'
          },
          {
            role: 'user',
            content: prompt
          }
        ],
        max_tokens: maxTokens,
        temperature: temperature
      })
    })

    if (!response.ok) {
      const errorText = await response.text()
      throw new Error(`API request failed (${response.status}): ${errorText}`)
    }

    const data = await response.json()

    if (!data.choices?.[0]?.message?.content) {
      throw new Error('Invalid API response format')
    }

    return data.choices[0].message.content
  }

  /**
   * 构建分析 Prompt
   *
   * 核心设计理念：
   * 1. 不只是让 AI 分类，而是让它进行深度推理
   * 2. 提供足够的上下文让 AI 理解场景
   * 3. 要求 AI 推断意图和关系，而不只是描述行为
   * 4. 让 AI 识别传统算法无法识别的模式
   */
  private buildPrompt(sequence: EventSequence): string {
    const simplifiedEvents = sequence.tokens.map(t => ({
      event: t.type,
      t: Math.round(t.relativeTime),
      ...(t.duration && { duration: Math.round(t.duration) }),
      ...(t.clusterCount && { people: t.clusterCount }),
      ...(t.avgMotionIntensity !== undefined && {
        motion: Math.round(t.avgMotionIntensity * 100) + '%'
      }),
      ...(t.position && {
        pos: `(${t.position.x.toFixed(1)}, ${t.position.z.toFixed(1)})`
      }),
      ...(t.targetId && { target: t.targetId })
    }))

    const windowDuration = Math.round(sequence.windowEnd - sequence.windowStart)
    const peakPeople = sequence.summary.peakClusterCount

    // 构建深度推理 Prompt
    return `You are an AI behavioral analyst for a LiDAR-based spatial intelligence system.

Your task is NOT just to classify behavior, but to REASON about what the events MEAN.
Traditional algorithms can detect motion and presence. YOU must infer INTENT and RELATIONSHIPS.

═══════════════════════════════════════════════════════════════
EVENT SEQUENCE (last ${windowDuration} seconds):
═══════════════════════════════════════════════════════════════
${JSON.stringify(simplifiedEvents, null, 2)}

═══════════════════════════════════════════════════════════════
STATISTICAL SUMMARY:
═══════════════════════════════════════════════════════════════
• Total entries: ${sequence.summary.totalEnters}
• Total exits: ${sequence.summary.totalExits}
• Max dwell time: ${sequence.summary.maxDwellDuration.toFixed(1)}s
• Current motion level: ${Math.round(sequence.summary.avgMotionIntensity * 100)}%
• Peak people count: ${peakPeople}

═══════════════════════════════════════════════════════════════
REASONING TASKS (Think step by step):
═══════════════════════════════════════════════════════════════

1. TEMPORAL PATTERN ANALYSIS:
   - What is the rhythm of the events? (rapid, steady, sporadic)
   - Are there any pauses that suggest decision-making?
   - Does the sequence suggest purposeful or aimless movement?

2. MULTI-TARGET RELATIONSHIP (if people > 1):
   - Did they enter together or separately?
   - Are they moving in sync (companions) or independently (strangers)?
   - Is one waiting for another (meeting/handoff)?
   - Did they leave together or separately?

3. INTENT INFERENCE:
   - What might this person/group be trying to accomplish?
   - Is the behavior consistent with normal activity or anomalous?
   - What would a security professional notice about this pattern?

4. WHAT TRADITIONAL ALGORITHMS MISS:
   - A simple motion detector sees "movement" - what do YOU see?
   - What social dynamics or intentions are hidden in this data?

═══════════════════════════════════════════════════════════════
RESPONSE FORMAT (JSON only):
═══════════════════════════════════════════════════════════════
{
  "behaviorPattern": "<confident_entry|hesitant_approach|exploring|loitering|quick_pass|repeated_entry|surveillance|waiting|meeting|following|coordinated|handoff|unknown>",
  "engagementState": "<engaged|hesitant|disengaged|exploring>",
  "confidence": <0.0-1.0>,
  "reasoning": "<2-3 sentences explaining your analysis>",
  "socialRelation": "<strangers|acquaintances|companions|unknown>",
  "intentInference": "<1 sentence: what you think they're trying to do>",
  "anomalyScore": <0.0-1.0, where 0=normal, 1=highly suspicious>,
  "narrativeSummary": "<1 sentence story: e.g., 'Person A was pacing while waiting for Person B, then they left together'>",
  "suggestedAction": "<optional: what the system should do>"
}

Output ONLY the JSON, no other text.`
  }

  /**
   * 解析 AI 响应
   */
  private parseResponse(text: string): GeminiInsight | null {
    try {
      // 提取 JSON（处理 markdown 代码块）
      const jsonMatch = text.match(/\{[\s\S]*\}/)
      if (!jsonMatch) return null

      const parsed = JSON.parse(jsonMatch[0])

      // 验证并规范化行为模式
      const validPatterns: BehaviorPattern[] = [
        'confident_entry', 'hesitant_approach', 'exploring', 'loitering',
        'quick_pass', 'repeated_entry', 'surveillance', 'waiting',
        'meeting', 'following', 'coordinated', 'handoff', 'unknown'
      ]
      const behaviorPattern: BehaviorPattern = validPatterns.includes(parsed.behaviorPattern)
        ? parsed.behaviorPattern
        : 'unknown'

      // 验证并规范化参与状态
      const validStates: EngagementState[] = ['engaged', 'hesitant', 'disengaged', 'exploring']
      const engagementState: EngagementState = validStates.includes(parsed.engagementState)
        ? parsed.engagementState
        : 'exploring'

      // 验证并规范化社交关系
      const validRelations: SocialRelation[] = ['strangers', 'acquaintances', 'companions', 'unknown']
      const socialRelation: SocialRelation = validRelations.includes(parsed.socialRelation)
        ? parsed.socialRelation
        : 'unknown'

      return {
        behaviorPattern,
        engagementState,
        confidence: Math.max(0, Math.min(1, parsed.confidence || 0.5)),
        reasoning: parsed.reasoning || '',
        suggestedAction: parsed.suggestedAction,
        timestamp: Date.now() / 1000,
        // 新增深度推理字段
        socialRelation,
        intentInference: parsed.intentInference || '',
        anomalyScore: Math.max(0, Math.min(1, parsed.anomalyScore || 0)),
        narrativeSummary: parsed.narrativeSummary || ''
      }
    } catch (error) {
      console.error('[AIService] Failed to parse response:', error)
      return null
    }
  }
}

/**
 * 创建默认 AI 提供商配置
 */
export function createDefaultProvider(type: AIProviderType): AIProvider {
  if (type === 'gemini') {
    return {
      type: 'gemini',
      name: 'Gemini',
      apiKey: '',
      selectedModel: 'gemini-3-flash-preview',
      maxTokens: 1024,
      temperature: 0.7
    }
  } else {
    return {
      type: 'custom',
      name: 'Custom API',
      apiKey: '',
      baseURL: 'https://www.packyapi.com',
      selectedModel: 'gpt-4o',
      maxTokens: 1024,
      temperature: 0.7
    }
  }
}

/**
 * 从 localStorage 加载 AI 配置
 */
export function loadAIConfig(): AIProvider | null {
  try {
    const saved = localStorage.getItem('radarsense_ai_config')
    if (saved) {
      return JSON.parse(saved)
    }
  } catch (error) {
    console.error('[AIService] Failed to load config:', error)
  }
  return null
}

/**
 * 保存 AI 配置到 localStorage
 */
export function saveAIConfig(provider: AIProvider): void {
  try {
    localStorage.setItem('radarsense_ai_config', JSON.stringify(provider))
  } catch (error) {
    console.error('[AIService] Failed to save config:', error)
  }
}
