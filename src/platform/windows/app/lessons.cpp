#include "lessons.hpp"

namespace bgtv::app {

// Project-authored practice texts (no third-party corpus).
const std::vector<Lesson>& lessons() {
    static const std::vector<Lesson> v = {
        {"nguyen-am", L"Nguyên âm có dấu mũ, móc, trăng", L"â ê ô ă ơ ư đ Â Ê Ô Ă Ơ Ư Đ",
         L"Telex: aa ee oo aw ow uw dd · VNI: a6 e6 o6 a8 o7 u7 d9"},
        {"dau-thanh", L"Năm dấu thanh", L"á à ả ã ạ ế ề ể ễ ệ ố ồ ổ ỗ ộ",
         L"Telex: s f r x j · VNI: 1 2 3 4 5 (gõ sau nguyên âm)"},
        {"tu-don", L"Từ đơn thường gặp", L"việt nam học tiếng người đường nước được",
         L"Ví dụ: vieetj = việt, nguwowif = người"},
        {"tu-ghep", L"Từ ghép", L"thành phố trường học quyển sách khuyến khích", L"Thanh có thể gõ cuối từ: truwowngf"},
        {"cau-1", L"Câu ngắn 1", L"Hôm nay trời đẹp, chúng tôi đi học.", L"Dấu câu kết thúc từ, không cần Space trước dấu phẩy."},
        {"cau-2", L"Câu ngắn 2", L"Bộ gõ tiếng Việt giúp bạn gõ nhanh và đúng.", L"Gõ chậm mà đúng trước, rồi tăng tốc."},
        {"cau-3", L"Câu ngắn 3", L"Người Việt Nam yêu quê hương đất nước.", L"Chú ý ươ: uwow hoặc uow (Telex), u7o7 (VNI)."},
        {"doan-1", L"Đoạn văn: Quê hương", L"Quê hương tôi có con sông xanh biếc. Mỗi sáng, nắng vàng trải dài trên những cánh đồng lúa chín.", L"Gõ cả đoạn; từ được chấm khi gõ xong (sau Space hoặc dấu câu)."},
        {"doan-2", L"Đoạn văn: Học tập", L"Học tập là con đường giúp mỗi người hiểu biết thêm về thế giới. Hãy kiên trì luyện tập mỗi ngày.", L"Mỗi lỗi trừ 1 điểm trên thang 100."},
        {"doan-3", L"Đoạn văn: Công nghệ", L"Máy tính giúp chúng ta làm việc nhanh hơn. Bộ gõ tiếng Việt giúp viết đúng chính tả và đủ dấu.", L"Bấm Kết thúc nếu muốn dừng sớm; ký tự chưa gõ tính là lỗi."},
        {"dai-1", L"Bài dài · 1 phút", L"Mùa thu Hà Nội có gió heo may se lạnh. Những hàng cây ven hồ bắt đầu thay lá, mặt nước phẳng lặng phản chiếu bầu trời trong xanh. Người đi dạo thong thả trên phố.", L"≈ 162 ký tự — khoảng 1 phút ở tốc độ 30 từ/phút."},
        {"dai-2", L"Bài dài · 2 phút", L"Mỗi buổi sáng, chợ quê họp từ khi trời còn mờ sương. Các bà, các chị gánh rau xanh, trứng gà và những thúng gạo mới đến bày bán. Tiếng chào mời rộn rã khắp nơi. Trẻ con theo mẹ đi chợ, mắt tròn xoe nhìn những chiếc bánh đa, bánh đúc nóng hổi. Chợ tan khi nắng lên cao, để lại con đường làng yên ả như cũ.", L"≈ 304 ký tự — khoảng 2 phút ở tốc độ 30 từ/phút."},
        {"dai-5", L"Bài dài · 5 phút", L"Gõ tiếng Việt nhanh và chính xác là một kỹ năng cần thiết trong học tập và công việc hằng ngày. Khi mới bắt đầu, bạn nên đặt hai tay đúng vị trí trên hàng phím cơ sở, mắt nhìn màn hình thay vì nhìn bàn phím. Hãy gõ chậm nhưng đều tay, chú ý từng dấu thanh và dấu mũ. Với kiểu gõ Telex, bạn có thể gõ dấu ở cuối mỗi từ, vì vậy không cần dừng lại giữa chừng để suy nghĩ. Sau vài ngày luyện tập, các ngón tay sẽ tự ghi nhớ vị trí phím và tốc độ sẽ tăng lên rõ rệt. Đừng quên nghỉ ngơi sau mỗi ba mươi phút để đôi mắt và cổ tay được thư giãn. Một mẹo nhỏ là luyện những đoạn văn có nội dung bạn yêu thích, như truyện ngắn, bài báo hay nhật ký của chính mình. Khi đã quen, hãy đặt mục tiêu cao hơn: gõ trọn một trang văn bản mà không mắc lỗi nào.", L"≈ 741 ký tự — khoảng 5 phút ở tốc độ 30 từ/phút."},
    };
    return v;
}

}  // namespace bgtv::app
