package com.example.greenhouse.controller;

import com.example.greenhouse.entity.PlantStandard;
import com.example.greenhouse.entity.SensorData;
import com.example.greenhouse.repository.PlantStandardRepository;
import com.example.greenhouse.repository.SensorDataRepository;
import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.web.bind.annotation.*;

import java.util.HashMap;
import java.util.List;
import java.util.Map;

@RestController
@RequestMapping("/api/ai")
public class AiAgentController {

    @Autowired
    private PlantStandardRepository plantRepo;

    @Autowired
    private SensorDataRepository sensorRepo;

    @PostMapping("/chat")
    public Map<String, Object> chat(@RequestBody Map<String, String> body) {
        String question = body.getOrDefault("question", ""); // 用户输入的话

        StringBuilder answer = new StringBuilder();

        // 1. 尝试从用户的话里提取植物名称（去植物库里匹配）
        List<PlantStandard> plants = plantRepo.findAll();
        PlantStandard matchedPlant = null;
        for (PlantStandard p : plants) {
            if (question.contains(p.getName()) || question.contains(p.getCategory())) {
                matchedPlant = p;
                break;
            }
        }

        // 2. 获取最新的大棚环境数据（假设设备是 gh001）
        SensorData currentData = sensorRepo.findTopByDeviceIdOrderByIdDesc("gh001");

        // 3. 开始组装“智能”回复
        if (matchedPlant == null) {
            answer.append("您好，我是大棚智能管家。请问您想咨询哪种植物？（比如：番茄、黄瓜、生菜）");
        } else {
            answer.append("为您找到【").append(matchedPlant.getName()).append("】的种植标准：\n");
            answer.append("适宜温度：").append(matchedPlant.getTempMin()).append("-").append(matchedPlant.getTempMax()).append("℃；");
            answer.append("适宜湿度：").append(matchedPlant.getHumiMin()).append("-").append(matchedPlant.getHumiMax()).append("%。\n\n");

            // 4. 如果库里有当前大棚数据，做对比诊断
            if (currentData != null) {
                answer.append("结合大棚当前最新数据（温度 ").append(currentData.getTemp())
                        .append("℃，湿度 ").append(currentData.getHumi()).append("%）：\n");

                boolean isWarning = false;

                // 温度诊断
                if (currentData.getTemp() > matchedPlant.getTempMax()) {
                    answer.append("⚠️ 当前温度偏高，超过了").append(matchedPlant.getName()).append("的上限，建议开窗通风或开启湿帘降温。\n");
                    isWarning = true;
                } else if (currentData.getTemp() < matchedPlant.getTempMin()) {
                    answer.append("⚠️ 当前温度偏低，低于下限，建议关闭通风口并做好保温。\n");
                    isWarning = true;
                }

                // 湿度诊断
                if (currentData.getHumi() > matchedPlant.getHumiMax()) {
                    answer.append("⚠️ 当前湿度偏大，容易引发病害，建议加强通风排湿。\n");
                    isWarning = true;
                } else if (currentData.getHumi() < matchedPlant.getHumiMin()) {
                    answer.append("⚠️ 当前湿度偏干，建议启动喷雾或滴灌系统补水。\n");
                    isWarning = true;
                }

                if (!isWarning) {
                    answer.append("✅ 当前环境温湿度非常适宜，请继续保持。");
                }

            } else {
                answer.append("目前暂未获取到大棚实时数据，请确认设备是否在线。");
            }
        }

        // 5. 包装返回结果（模拟大模型的流式返回格式，前端好处理）
        Map<String, Object> result = new HashMap<>();
        result.put("code", 0);
        result.put("reply", answer.toString()); // 机器人回复的文本
        return result;
    }
}