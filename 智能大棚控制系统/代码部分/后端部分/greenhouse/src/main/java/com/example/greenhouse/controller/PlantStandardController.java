package com.example.greenhouse.controller;

import com.example.greenhouse.entity.PlantStandard;
import com.example.greenhouse.repository.PlantStandardRepository;
import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.web.bind.annotation.*;

import java.util.List;

@RestController
@RequestMapping("/api/plant")
public class PlantStandardController {

    @Autowired
    private PlantStandardRepository repository;

    // 查询全部植物
    @GetMapping("/all")
    public List<PlantStandard> all() {
        return repository.findAll();
    }

    // 按名称或类别模糊搜索
    @GetMapping("/search")
    public List<PlantStandard> search(@RequestParam String keyword) {
        return repository.findByNameContainingOrCategoryContaining(keyword, keyword);
    }

    // 新增一条植物标准（给管理端或你自己用）
    @PostMapping("/add")
    public PlantStandard add(@RequestBody PlantStandard plant) {
        return repository.save(plant);
    }

    // 删除
    @DeleteMapping("/{id}")
    public String delete(@PathVariable Long id) {
        repository.deleteById(id);
        return "已删除";
    }
}