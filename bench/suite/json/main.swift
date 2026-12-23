import Foundation

var doc = "["
for i in 0..<95000 {
    if i > 0 { doc.append(",") }
    doc.append("{\"id\":\(i),\"name\":\"item\(i)\",\"tags\":[\"a\",\"b\",\"c\"],\"nested\":{\"x\":\(i % 100),\"y\":[1,2,3],\"ok\":true,\"none\":null}}")
}
doc.append("]")
let inLen = doc.utf8.count
let v = try! JSONSerialization.jsonObject(with: Data(doc.utf8), options: []) as! [Any]
let out = try! JSONSerialization.data(withJSONObject: v, options: [])
print("in=\(inLen) items=\(v.count) out=\(out.count)")
