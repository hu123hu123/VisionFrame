// 示例脚本：按边缘密度给零件分级
// Inputs["value"] = 上游给的平均灰度（边缘图上就是边缘密度）
new
{
    level = Inputs["value"] > 40 ? 3.0 : (Inputs["value"] > 20 ? 2.0 : 1.0),
    ok = Inputs["value"] > 10 ? 1.0 : 0.0
}
