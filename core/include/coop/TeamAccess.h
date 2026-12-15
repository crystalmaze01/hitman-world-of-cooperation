#pragma once
#include <algorithm>
#include <cstdint>
#include <string_view>
#include <unordered_map>

namespace coop::access {
// P29 intel facts, reserved prefix. Numeric catalog identifiers only.
// Local item creation always uses the catalog, never a peer-provided asset id.
// HITMAN 3.300.0 non-equippable keys, passes and quest credentials.
struct Entry { uint64_t key; std::string_view repository; };
inline constexpr Entry Catalog[]={
    {0xACCE00F17A32DCEDull,"50333564-9467-4310-8b96-295a5965bbe7"},
    {0xACCE011CB2C85567ull,"fd210418-c0f5-4cf8-a384-fe38185eabef"},
    {0xACCE0449813EF3E7ull,"52999dd0-fdae-4679-ac57-62d483f9d6c7"},
    {0xACCE05B5C62E9A35ull,"89b0ab1a-925a-4000-9317-71d0d3a85701"},
    {0xACCE05BB9F82517Eull,"5577a315-8cf3-44c1-88f0-a11df8ede11b"},
    {0xACCE062A48D5401Aull,"27f09df0-93ac-4222-a546-f60d7af8b5f6"},
    {0xACCE07F6327638CBull,"601e72ee-7d29-4f6d-86a9-72026efe9cd4"},
    {0xACCE08708C2A7CBAull,"4c4bde86-fef5-49f4-87a7-81e8dcacb55d"},
    {0xACCE08F5BCEB691Eull,"f3b93782-4088-44c4-973a-a878733d7b1c"},
    {0xACCE092C42F5DA17ull,"80b8f4f8-c4ce-4367-99d4-9c7ffe219393"},
    {0xACCE09C28928D0D9ull,"ba907f07-49e3-4dcd-86d2-687ed34cc5ac"},
    {0xACCE0A982CA335BEull,"3882a95e-99a0-409e-87b1-74d320463347"},
    {0xACCE0B6ADCB74C8Dull,"428fb928-2ac4-4407-a894-7bbb9bc9d756"},
    {0xACCE0BD514111BE7ull,"7b5f8f1c-06a3-4ea7-bb27-8d39d5916e86"},
    {0xACCE0F8E81247868ull,"5ad2ea8f-d21a-4432-a891-25fcea11fd83"},
    {0xACCE10A55641E720ull,"b2a451bf-bdd2-4c94-84df-079fc1e09327"},
    {0xACCE11194AEF31CCull,"a6c50cea-279f-4f30-ad11-88afa0a143b2"},
    {0xACCE11866D181F0Cull,"b23c6278-6d41-4f3a-923a-0d8b1ec8ee94"},
    {0xACCE127F8AC82746ull,"0f27950f-7bbe-4923-b0ad-2953774ad7d2"},
    {0xACCE12A417CE7AAFull,"f643adc1-f7ba-4688-8eb8-7c192afa1a16"},
    {0xACCE12EAAC49C2E2ull,"1c3dfcb0-d8d8-4b81-8fca-8ccf1efe5945"},
    {0xACCE1484EA216DDFull,"ad1cd6d0-c2a8-497f-903d-78237e1d087e"},
    {0xACCE159BE171F0F3ull,"f08fd103-a10f-47fa-9333-00d1e35db046"},
    {0xACCE15BC2A293EB9ull,"9c657d58-f3e0-4268-854f-790d60089a5e"},
    {0xACCE177093E3B72Aull,"007a63ae-5276-4ae4-a8d0-130f58145554"},
    {0xACCE18AEBB90A80Aull,"e3b5ea05-9d49-4aff-afe8-9fccb579c610"},
    {0xACCE1C4AE389EF7Bull,"fb6c765f-f9d7-4cf6-9f6d-cf32238a0eb4"},
    {0xACCE1D76DBAC2BD9ull,"48ba11b2-cfb3-4f1b-8e44-0902bdfd6f48"},
    {0xACCE20DD1C7FAC15ull,"abba50a7-d87e-418a-aa36-fa9c3e915b6d"},
    {0xACCE21B13DE494C1ull,"75e9ccad-3f9a-4c19-bba6-b00ea5cb9e8b"},
    {0xACCE21F755F1263Full,"e56b86f9-dfcc-4525-8073-cb4042171c84"},
    {0xACCE230E7E73DD1Dull,"9e65427c-3925-4e35-b154-4e9fe420ef96"},
    {0xACCE2360337D8F1Aull,"943e683d-b163-486a-8c5e-8998a7e6e7c5"},
    {0xACCE2393168F0DA8ull,"17c8b3e5-6cd7-46ed-bc00-6f1f3e803e31"},
    {0xACCE23C4F62EF7AEull,"8d0bf1d3-d405-4f96-9cd1-d6f3955b6d60"},
    {0xACCE266233B6B729ull,"c52045f0-0cfe-4720-bf2e-93318c1dfcec"},
    {0xACCE273E011E733Aull,"45213c3c-2d0f-49f2-8cea-311597cce70a"},
    {0xACCE2891627E8AFAull,"77947d1b-7dcb-4da6-8cfc-b8f2b3e0f740"},
    {0xACCE293374825D04ull,"5761d4f2-ee0d-4b8f-8df4-dfd7bda23a24"},
    {0xACCE296B0AE7855Bull,"cb2f7477-5231-4804-9545-c511889a9ce3"},
    {0xACCE29A2E412DC32ull,"c66e81cb-6239-47da-a85c-91e8bf97ce5f"},
    {0xACCE29CF0CCE5CBDull,"55d34557-5b46-422f-84ce-7bb13cfcef96"},
    {0xACCE29F997FFBDB8ull,"07e32db3-c369-4712-81dd-99245b0c9408"},
    {0xACCE2BCDC9229DBDull,"e74474e3-6d84-40b7-82a2-179388e863fc"},
    {0xACCE2C06DC19046Aull,"6615e074-9017-46a8-b8a7-9af70346a7b3"},
    {0xACCE2C9D6200DA95ull,"077a5a44-f387-410e-bf23-7ba70ae31c37"},
    {0xACCE2CE5875E8761ull,"1448462c-f9db-40ac-9465-28bafb918a89"},
    {0xACCE2E08F5EB75D7ull,"d35f6360-967f-4067-9b8e-d87d94914aeb"},
    {0xACCE2ECCB66A7E27ull,"d4ebb45e-f926-4da8-8b84-b3721e348554"},
    {0xACCE2F84D97A39EDull,"c8a504a7-c018-4ea6-8625-09d2124ea47c"},
    {0xACCE2FAE64D28F71ull,"53f3fdda-86c4-437e-ab24-96bca078201b"},
    {0xACCE309B5B0CCC78ull,"d8a39565-98d0-43ac-9791-772266e296d0"},
    {0xACCE30E3EB2DB562ull,"1199dd3c-1f48-4d2c-97a9-7824ef0b9d93"},
    {0xACCE311EB4D6F448ull,"66632ec7-5782-4189-8568-59b7e95fffe3"},
    {0xACCE315E6A459856ull,"6bcea227-a183-4c70-b98a-31a4ff4e6697"},
    {0xACCE3305B686CCFFull,"0183a8df-60e0-49a3-805e-b86cf6684bf4"},
    {0xACCE3439DFD5C41Full,"6526cae3-e7e0-4977-8004-f3400201c29e"},
    {0xACCE3457325F8469ull,"e3640fa0-96cf-4b96-8a6d-6cfdd06b2781"},
    {0xACCE351240B80F22ull,"c8138ca9-1377-456c-a9ab-c6700f48bf8b"},
    {0xACCE352ADCA9825Full,"64da56e6-f0ad-40ab-8c8e-5842a924b3f7"},
    {0xACCE372016E27312ull,"b81f3401-6dfe-48a6-b3f4-7b1720876377"},
    {0xACCE375116CC144Dull,"f0f9747b-d723-4b2f-b929-1741b347af89"},
    {0xACCE3968AEB35440ull,"4af81c18-f5d7-4ecb-bfb5-9ebbbfb89a73"},
    {0xACCE39B3D02164EDull,"f3eb8eba-0cdd-4147-9b9b-551b6a3b5900"},
    {0xACCE3A5D2D6C821Cull,"1bf72d0f-cb85-453b-ab50-8a562b036145"},
    {0xACCE3ADEBB01BADAull,"9e9ca092-4a47-4bbf-9f9b-a06081f106c9"},
    {0xACCE3B3437341C42ull,"5b6d8018-38b1-4ebc-9ade-a86926331d18"},
    {0xACCE3E5A3A4331B7ull,"5bbf79a5-5a77-4b41-b154-0768e6bae6bf"},
    {0xACCE40BE26C640D6ull,"97f976fe-2f6e-4539-b929-84d865653c75"},
    {0xACCE4223E896A727ull,"17b8687c-a49f-439d-9d22-25ba0f000250"},
    {0xACCE43A785823A85ull,"7597e4c5-aeed-40da-9641-987e39089157"},
    {0xACCE45D857A20C1Full,"75323d28-492d-4952-9fcf-a0eff943695c"},
    {0xACCE465A0CC228B5ull,"32afbfc0-f55d-48b9-913b-a3865659ca51"},
    {0xACCE47BF172B609Bull,"aae73613-fb7a-4d29-a55b-b949f7de0371"},
    {0xACCE48A1590190D3ull,"350949dd-941e-4c7f-b785-bd4f4f136229"},
    {0xACCE49194367F04Bull,"78adb05a-9593-4575-ac39-e4defb78d4ce"},
    {0xACCE4A7D531F4FC3ull,"56829d01-73e6-4248-a771-ecfd9e9dcce6"},
    {0xACCE4AFA9BA17D7Aull,"2cac278e-49a1-47d7-893e-ecc98f35a739"},
    {0xACCE4B9B93AC19B1ull,"c53569c7-54c6-4925-84d9-aab2020987a5"},
    {0xACCE4BC867AA3F54ull,"3ce879c3-e39e-4e8f-92e7-aceee877978a"},
    {0xACCE4C2726670469ull,"e757a3de-a6f7-4604-8e6c-d8f94ccec833"},
    {0xACCE4D982B9FA87Bull,"96194976-c337-4d87-a32e-ca191ea43e60"},
    {0xACCE4E5F44E56AF2ull,"92c58490-d0b5-421f-803c-755ea7a6e1b0"},
    {0xACCE4F8088CCD7CAull,"46565e1c-8fd8-42d2-bca1-7ec1892b23c6"},
    {0xACCE5048BA5A2793ull,"d02e8d42-8a47-4501-b870-f20802c340d8"},
    {0xACCE519E422DD9D6ull,"3e176a59-7be7-4b10-a62b-41b4206d0b19"},
    {0xACCE53EDEADA20ABull,"2d0293ca-4d7c-471d-9189-2c6a9506a710"},
    {0xACCE559738480283ull,"e5aba0db-3683-41a5-9f02-f8e7e92ce606"},
    {0xACCE55F3CABB4F67ull,"8c634075-39ff-4291-bdab-6db3ebbf6c9a"},
    {0xACCE56EB2EE2EF35ull,"0534286f-22a0-45de-8964-ddd44d6f0c5f"},
    {0xACCE58FD6903244Aull,"ac849e49-f0b4-4d79-ac18-a52a050abe0e"},
    {0xACCE5A3505B66715ull,"07e878f8-d245-4cad-a3c2-34bbbd9aecb8"},
    {0xACCE5B73E3722D41ull,"2ad76caf-8af3-44b1-904b-fd99b23550f1"},
    {0xACCE5BC58F7D8DB3ull,"be0dfc77-f058-464c-acc4-a9d20525b37e"},
    {0xACCE5C49C0D5623Aull,"ed779b3c-712c-4e2b-aa30-22d7a3aa3422"},
    {0xACCE5C5C4C007186ull,"eba9e8f6-338a-4df6-8303-3c943f0f43f9"},
    {0xACCE5C89C7A901B2ull,"393b9b8f-b2b9-41ec-aab4-65972792b1da"},
    {0xACCE5D91F8EA903Eull,"5e180768-d425-4de1-8760-dfd7cf712683"},
    {0xACCE5DE21556D4DEull,"9278d474-0511-469a-9004-146d9b8b69fc"},
    {0xACCE5EAA6DF73121ull,"21651516-90a3-4a02-bc8b-600beb153684"},
    {0xACCE5EEB977A83B6ull,"9b6ca30f-f9ad-471d-867d-870316f36185"},
    {0xACCE5F4359A2C8A7ull,"10eabf03-0e75-42c9-b43c-28e058bd0742"},
    {0xACCE5FE54D8B6F97ull,"fe674565-0967-4575-9562-fbd0a43efb02"},
    {0xACCE605E062FC27Aull,"7d151c3e-71e6-43f1-9a8f-f5dc94437523"},
    {0xACCE613275A4A9FEull,"091b69e6-be1f-461d-918c-a9ab554cfcca"},
    {0xACCE62B6CB33803Aull,"bc1db1a0-d47a-47f7-aaa0-e38f84df7876"},
    {0xACCE65212903CC93ull,"de030128-b3f3-4a20-91ce-4bc3592fdb86"},
    {0xACCE66BF2A506C1Dull,"cc978ceb-74b0-47b4-9416-89b413d7e7cc"},
    {0xACCE67571D3CF129ull,"a8b92e77-3fa4-48f1-9284-c584064d8168"},
    {0xACCE68991B4D5CE2ull,"584d3e2e-a278-4cfa-9d8d-f8777d3f46f2"},
    {0xACCE68DC981D4BAEull,"4230e980-b4d2-4b6c-ae94-ce1b8b1c524f"},
    {0xACCE690D69D23332ull,"a318e8cc-9eb7-4669-ab14-d791e6c5df8c"},
    {0xACCE69E7681A767Full,"2f84d7c2-50c7-4ef0-8cf7-eca52f385314"},
    {0xACCE6A33B1BB5320ull,"e284db0e-bb6e-4e8e-8f7c-a1aba17a1868"},
    {0xACCE6F3AF911C068ull,"a6db8faa-59f1-4b8a-9477-7db050f521b9"},
    {0xACCE6F7DD294C056ull,"b122dbe2-b25e-400a-adcc-105060f08bd7"},
    {0xACCE71893FD9E6CDull,"063b6f49-3761-4aa5-93d5-96e2d5f3f8bc"},
    {0xACCE7262CD86872Bull,"3733fd70-5170-4593-b88e-8979ff2e49b1"},
    {0xACCE7414CF411DE8ull,"716b351a-1e2e-4b12-b405-b030763f301e"},
    {0xACCE7477A2C53E5Cull,"95e331a0-605f-40a2-9334-30ae1a3bc983"},
    {0xACCE758E9A2E6C64ull,"b95ef647-464c-4d63-ac25-9c621efda4a2"},
    {0xACCE76DF32FFD17Eull,"b047ce37-432d-44a7-8af8-5b18e00dddeb"},
    {0xACCE77C8B9DD7CD9ull,"39fafc6d-bc11-4087-91ec-6ae251ac7a93"},
    {0xACCE77ECDDCEAADDull,"48b4bea9-8c1f-43f8-9406-568b590c853a"},
    {0xACCE78719B39CD47ull,"a71761be-a826-4b4c-8e02-615a466b394d"},
    {0xACCE7B6A157D8CB9ull,"7793dd40-c154-4831-8b93-6864e2ba9db2"},
    {0xACCE7BBD535FA61Bull,"299d0a44-3453-489f-8ca0-b9abe523d1d1"},
    {0xACCE7BDB6DCC2F2Eull,"80817803-c62e-4e64-8709-e1acfa23d1ee"},
    {0xACCE7BEAEF4D1551ull,"714d190e-8284-4b92-b6b4-211dea1e8cc2"},
    {0xACCE7D80E7146FEDull,"d9e35019-1bf3-4ad6-8016-5b62dbf5e2ab"},
    {0xACCE7E01DC6867E3ull,"51123583-df1f-44bb-8e9f-dbf094398008"},
    {0xACCE7E1265468D5Eull,"e43af556-5862-4383-94f0-fb229cd352ca"},
    {0xACCE7F2C29FF5AB9ull,"4c1077d1-721a-44c1-aec6-1c138cc2db23"},
    {0xACCE80B8D7394330ull,"366ea526-0f3e-41c3-8cb9-5d7b985ccf00"},
    {0xACCE836F8BDB565Aull,"69f843a8-320d-47cf-ac96-e9ebba06415f"},
    {0xACCE84C859514B2Eull,"5118453e-eb21-47cd-993c-f2b12e368806"},
    {0xACCE84E991A090E9ull,"2092f606-e9e5-4525-be09-9b4d6b597f2c"},
    {0xACCE8548DB66E8DFull,"763bf848-a446-45b3-a737-f6e4f9a71c1f"},
    {0xACCE8661410D990Bull,"544a2826-23d1-4e4e-86d5-b3301f2d032a"},
    {0xACCE86A18FE71FAEull,"fe1e5126-bde1-451f-9651-cadbeaad730f"},
    {0xACCE872E7B950921ull,"364b4c68-f429-4555-a689-6bbf7a888cc6"},
    {0xACCE87CF698A89E0ull,"1cdbddb4-9cc3-4ca2-a7fa-84dabb60f2f3"},
    {0xACCE8844972BA30Bull,"50a25307-8042-4b5c-b1d4-7f1d3e501fbb"},
    {0xACCE88C86B547568ull,"e492898b-f1db-4321-98a2-da0ee0eb0a44"},
    {0xACCE8A720E7232A4ull,"579b1178-b1ac-4ba4-907a-627d072914ea"},
    {0xACCE8B3F6DD11970ull,"8432b032-83ab-48e7-aa19-fc4defe7fd2c"},
    {0xACCE8B63B1EDB164ull,"6975834b-f1eb-470d-a8bd-2c419da99ab6"},
    {0xACCE8C55049BC9AFull,"8d21a3fa-784c-4cb6-9172-b9e90f3920c4"},
    {0xACCE8EE8F47195A0ull,"592dfc11-1018-4b5d-87c2-7e0df1dbeaa5"},
    {0xACCE919AA0ED596Dull,"bf937680-9b07-4328-8c3e-49b87d043859"},
    {0xACCE9300AC6259BAull,"8b211b88-4e36-436b-bf17-df0cd586d49a"},
    {0xACCE937C60600907ull,"860ce266-8eba-407b-bdf2-249c246d097c"},
    {0xACCE951B23C7D824ull,"09c53c08-7ad6-4d2a-98a0-a007604c5649"},
    {0xACCE95FF5C5243C8ull,"cd7d331d-d81d-48df-a1e3-013131bfaf47"},
    {0xACCE9864AF2FD5EAull,"3daa1e8a-5d5a-4f08-b9d5-982b6fd678aa"},
    {0xACCE986A31EBAEDCull,"8584ef38-6b20-4900-81d0-edaa7f685b4c"},
    {0xACCE993B2C3A36E5ull,"ef155ff9-4abf-4b8e-b1f0-8b4989fa95da"},
    {0xACCE9C3D4224C254ull,"21f43ca3-1daa-46f8-ace9-423095332479"},
    {0xACCE9C9860533A11ull,"85d5b66f-ce1d-4b73-acac-3df182496bb6"},
    {0xACCE9D1B959CF22Cull,"49b7f3df-d05f-4fbb-b4ab-6279d330bfb4"},
    {0xACCEA10D528D1219ull,"dabe2d27-d2a0-47f1-adec-4a2f48e86b05"},
    {0xACCEA125F774A164ull,"cc0ec598-55cc-48ca-8bbd-205c51c31046"},
    {0xACCEA19FF7953F78ull,"990892b5-c1d0-457c-9712-ac9204704551"},
    {0xACCEA1EE30616F5Bull,"09badac0-685a-4bc1-ba57-2a88b9e02187"},
    {0xACCEA4E747AB1A3Bull,"3049a14b-c82f-487c-8317-ee252cea807e"},
    {0xACCEA564CC657760ull,"badffd2b-bd90-4934-82ad-a3545318ddf2"},
    {0xACCEA616C4346B85ull,"c7bcb27e-f069-4e23-9b6f-aaefddb914ec"},
    {0xACCEA629C5A2E2D3ull,"d55a6597-5857-4a26-8927-44d889946f62"},
    {0xACCEA682C5F400C6ull,"38efe99b-db11-436e-9698-2fa5dc065f06"},
    {0xACCEA6843109304Full,"6fa9eb8b-556e-41e5-b285-4acd314cc63a"},
    {0xACCEA789F31D8050ull,"12784412-8695-48aa-804b-87711d13b189"},
    {0xACCEA7A880AF338Full,"21e09508-237d-400c-8895-d1e71852a445"},
    {0xACCEA86B3C154C56ull,"a61d0f7d-f4dc-4fe2-a5c3-b90c71206642"},
    {0xACCEA92F5347C7BEull,"8ffa3b1f-7989-4dbb-81db-2bdcbe0cc316"},
    {0xACCEA9D098281E1Dull,"075b4d94-debb-44cf-b12b-5bfb3deddbd1"},
    {0xACCEAA5600026FFCull,"77db8e3a-65f5-4eb9-8652-96c2f805f770"},
    {0xACCEABF93BEDA9EAull,"3452ccd6-705f-4d5f-9753-5b67c937c26c"},
    {0xACCEAD6F25BD278Cull,"f8babc64-d6a5-4e7f-aeb0-3d7a7164e54f"},
    {0xACCEAF4CF5F5D4B7ull,"ed57345a-6882-40c4-ab98-b935c3e0eac0"},
    {0xACCEAF85C8642291ull,"88a02bfd-ee50-4d83-8a37-b4eba5e88cb3"},
    {0xACCEB02D27FDA720ull,"1cb3588e-2c08-491e-9731-287f6bc335e4"},
    {0xACCEB0EC051DCAE4ull,"904ead7a-eecc-41fe-9b96-fa703eef6724"},
    {0xACCEB1E4C5CD2221ull,"484883e7-41ae-4ccd-adda-0d01596dece0"},
    {0xACCEB2141517CC96ull,"311e3093-49ad-4244-8070-a69148df4d6f"},
    {0xACCEB281E906284Dull,"e7a4c4e1-6d42-4e0a-8047-af221c6fc0b3"},
    {0xACCEB2C4F688D211ull,"6d2bfbdb-9d5d-41b1-9074-270086ba917c"},
    {0xACCEB50F0C932C18ull,"e4dd3052-5e25-49ec-8a1e-826b1f320201"},
    {0xACCEB580897BE9C1ull,"71512bd7-e2e2-4e7a-b95e-7b8677bc6f1f"},
    {0xACCEB59060D41D40ull,"24a52263-f68f-4fdf-9c3c-8eac5c491cb0"},
    {0xACCEB62A228BBCEBull,"1d71317b-5cee-45a8-b560-2fddbe68a5f8"},
    {0xACCEB70EB0F88E2Dull,"4ffc99ab-ac92-429f-bbb9-802ecf4b3c6c"},
    {0xACCEB7AB94C8890Eull,"b9523cda-afc4-4be5-af46-de5e49e61ebf"},
    {0xACCEBA2070593A2Bull,"431b420b-28ca-468b-b4b9-e0774bbeeea0"},
    {0xACCEBAC7DAEAA531ull,"aa975a6b-e60a-47f1-8a5a-0bfc28284c6c"},
    {0xACCEBCF151251CF3ull,"dd71d5fd-276e-4e57-9fa0-082e56146476"},
    {0xACCEBE1A51F0386Bull,"c7e9808c-8ec9-4543-b8cb-f538d2ace0dd"},
    {0xACCEBE607926A28Full,"10a9e4e4-37ce-4de8-85ba-440a9b1e35c3"},
    {0xACCEBEB1E5238887ull,"26b3ea4b-c626-4d76-b164-b3509cccf0ff"},
    {0xACCEC0F83117763Cull,"1ad45788-f818-4765-b3f4-fda572d352f4"},
    {0xACCEC28C6A3D4E81ull,"4622b009-b247-497a-9abb-47c4d2487460"},
    {0xACCEC2E838BBD867ull,"a9ac365d-41aa-4302-b9dc-22b1541c4c2e"},
    {0xACCEC318872CB35Aull,"114b91c7-9229-4ba2-897b-e295355522f9"},
    {0xACCEC53F54E3D168ull,"16fed0f0-c039-40dd-82ee-8d364d4643b8"},
    {0xACCEC5FFFE296F09ull,"583d2994-7db5-44f1-bd73-d9706577d756"},
    {0xACCEC66FC46CACBCull,"f8fd3a90-c957-49d6-ac69-a312b1bf6828"},
    {0xACCEC7020B4BA1F1ull,"f0dceb55-1e88-4fe4-a34c-6526c8734fb4"},
    {0xACCEC792086D1CEEull,"3f6688ca-c7c5-4436-9f1c-a561fee90bea"},
    {0xACCECAC019122152ull,"ba9a6580-e7b9-4210-ab72-4a0d5a9329c0"},
    {0xACCECD63F4DC78A5ull,"9c07f7eb-ee06-4d55-8f9c-433ea29f51f4"},
    {0xACCECEFAF85D563Bull,"a9debd40-0840-4d44-a035-477295f3d001"},
    {0xACCECFF114045514ull,"20522ae0-9337-4900-aa6a-560c116c88d9"},
    {0xACCED0A795747925ull,"d05f9d6a-eb2f-410e-81cd-e7318edefd22"},
    {0xACCED250DCD4643Bull,"2320cbe5-0cfb-4e99-9155-7ec1fe17fc39"},
    {0xACCED29EF6E65264ull,"efe40b4b-ab5c-4d49-929e-f64c36fe4a26"},
    {0xACCED2BBE03DF896ull,"64bd4793-957e-489a-8189-9db8341753ae"},
    {0xACCED2EA8E876B35ull,"64e95f20-0422-4432-ac5d-c1c9867e0a82"},
    {0xACCED3D35978A6FCull,"8a4de55f-561a-48e4-9a1c-dfb81344bac7"},
    {0xACCED45E07369342ull,"5f9481cf-3cbf-4f9c-9394-c60d23753681"},
    {0xACCED4F59990743Eull,"ab302531-d24a-4770-ae14-fd9ef40fb11b"},
    {0xACCED52EAFFE21F6ull,"b89b1ee0-1605-42ab-b86c-0bf43a9b2e6e"},
    {0xACCED5BEBBEF12A6ull,"88503ca5-299d-409a-a7cd-2f0d121f00d3"},
    {0xACCED69E22904436ull,"a4c7e4a5-351f-4729-862b-8556a1166b3b"},
    {0xACCED6AD56BD44A1ull,"c093f026-fde9-4876-8e47-9499af150ab3"},
    {0xACCED6E1DFE4B4E6ull,"2ac5fa04-e4b0-441e-9902-23680325bba4"},
    {0xACCED7B9C2A41E8Bull,"758d95ed-e9d2-4252-8848-ae17f572ccac"},
    {0xACCEDADE715E5EFEull,"c064a980-8cab-4596-a1c4-a686865008cd"},
    {0xACCEDB9BE2DEB973ull,"fb7558a6-72c2-4431-9ecf-5b05ddc650d3"},
    {0xACCEDC3D161D75E2ull,"d228edb5-f412-4ca1-8a5b-e7b0467ca336"},
    {0xACCEDCE73EA817A8ull,"faaf3a72-69ba-47f7-b71c-5b7ec76f2ab5"},
    {0xACCEDE0E1CCFF347ull,"a52943f8-c602-418c-91bd-b5049329cfd8"},
    {0xACCEDE3C6CCE794Bull,"1d39ca01-761f-45ca-a10f-856c75cb7b47"},
    {0xACCEDEF1F6B182F5ull,"edaf30c5-4a44-4ae6-af9b-c3592665b1b2"},
    {0xACCEE0BB0F0AE05Dull,"fc6f5f41-412e-43ed-b98e-fb740285f908"},
    {0xACCEE0C8CE0EE723ull,"d0d29d11-e408-427d-93bd-bb05b098f87f"},
    {0xACCEE14B5B5A5926ull,"605f66ae-e2e0-4e48-9438-93fa03adcedf"},
    {0xACCEE1F456522FE0ull,"4e30a2fd-0009-4086-8fe7-8dddad418287"},
    {0xACCEE42572F24FC9ull,"6165a878-6f4d-4ba7-8c59-04eea99f2ef7"},
    {0xACCEE437792EAD46ull,"3e4119d2-bd5a-485b-a9e2-084fbfba323c"},
    {0xACCEE50F147D0A94ull,"32b39cc0-d0e3-4301-bda6-a4e4cf198028"},
    {0xACCEE56B3813C117ull,"52c08c7e-6a63-414d-b747-39b4fbe8fa06"},
    {0xACCEE76D78390120ull,"cef6f51f-660a-4f8f-bcb4-340b698de7f5"},
    {0xACCEE7C16454B82Aull,"137b5482-42b4-40dd-a383-ee9730702756"},
    {0xACCEE98F15B33D4Aull,"2859db35-3805-49b7-9129-07da1309930c"},
    {0xACCEEEFA4F639DC4ull,"9877d2fb-9685-41e7-8812-2aecfce271b7"},
    {0xACCEEFD4A55DA27Cull,"2cff2cd2-a2a6-4b6c-a0d3-ad010f0cf821"},
    {0xACCEEFE72251F0C0ull,"36b7e37b-e264-4ad6-9214-1460a9bd3712"},
    {0xACCEF00EFDA62767ull,"5d2ffdf1-9722-459c-9163-6b9ee3dc250f"},
    {0xACCEF00F623375DCull,"77df77e4-8906-467e-8f99-64b2d6f3efda"},
    {0xACCEF21334E0F674ull,"68ec34da-3ac5-4a66-8de3-d3ce00dc154b"},
    {0xACCEF4CE3CAB3687ull,"fa8837e1-ed10-4201-ad5a-6a336301547b"},
    {0xACCEF5A5E5367C38ull,"83ada5b1-dc4f-44c5-8f85-aea267a75bd7"},
    {0xACCEF6E7D0A8B26Aull,"5d6501e0-4e35-432e-9243-e3df6c5ddbd0"},
    {0xACCEF7651A669AABull,"24ceb038-f4eb-4e2b-a5f8-93fa55df1869"},
    {0xACCEF850E954513Dull,"e59142e9-fd50-46d5-9a34-cb0852d086fc"},
    {0xACCEF8A75554923Bull,"6659df4c-0a18-4eff-8b0e-a087384e1ebc"},
    {0xACCEF8AE17428661ull,"f4b7fa05-d7f1-4fdf-95cd-e453b49f5a11"},
    {0xACCEFA3725FE433Aull,"e5a9424b-4aba-4334-b2a6-24f569a9e0bc"},
    {0xACCEFABA669DDD82ull,"66087e33-70fe-4358-894e-f79f5d016af6"},
    {0xACCEFB284882EB64ull,"b4093da7-f878-4dee-be47-fc9363549288"},
    {0xACCEFDACCDB1C0ABull,"40cf81f3-ea06-40b3-bcc9-335a1eb42944"},
    {0xACCEFF124514570Cull,"ef12566c-80ff-41ac-b9e8-19cd43e7d420"},
    {0xACCEFFBD8FDE0EF5ull,"be79f209-a9bf-4518-bbc2-681cb59670ea"},
};
constexpr uint64_t Key(std::string_view id) {
    if (id.size()!=36) return 0;
    uint64_t hash=14695981039346656037ull;
    for (char c:id) {
        if (c>='A' && c<='F') c=char(c+32);
        hash=(hash^static_cast<unsigned char>(c))*1099511628211ull;
    }
    return 0xACCE000000000000ull | (hash & 0xFFFFFFFFFFFFull);
}
inline const Entry* Find(uint64_t key) {
    if ((key>>48)!=0xACCE) return nullptr;
    auto end=Catalog+sizeof(Catalog)/sizeof(Entry);
    auto p=std::lower_bound(Catalog,end,key,[](const Entry& a,uint64_t b){return a.key<b;});
    return p!=end && p->key==key ? p : nullptr;
}
inline const Entry* Match(std::string_view id) {
    auto entry=Find(Key(id));
    if (!entry) return nullptr;
    for (size_t i=0;i<36;++i) {
        const auto c=id[i];
        if ((c>='A' && c<='F' ? c+32 : c)!=entry->repository[i]) return nullptr;
    }
    return entry;
}
// Read only the identity on the native ItemPickedUp event. Titles are
// translated and a pickup can be consumed before the next inventory scan.
inline const Entry* Pickup(std::string_view json) {
    constexpr std::string_view field="\"RepositoryId\"";
    auto pos=json.find(field);
    if (pos==json.npos) return nullptr;
    pos=json.find_first_not_of(" \t\r\n",pos+field.size());
    if (pos==json.npos || json[pos]!=':') return nullptr;
    pos=json.find_first_not_of(" \t\r\n",pos+1);
    if (pos==json.npos || json.size()-pos<38 || json[pos]!='"' || json[pos+37]!='"') return nullptr;
    return Match(json.substr(pos+1,36));
}
struct Record {
    bool granted=false, owned=false, submitted=false, warned=false;
    unsigned rejected=0;
    double next=0.;
    bool Observe() {
        const bool tell=!owned && !granted && !submitted;
        owned=true;
        return tell;
    }
    bool Due(double now) const { return granted && !owned && !submitted && rejected<3 && now>=next; }
    void Requested(bool accepted,double now) {
        if (accepted) { submitted=true; next=now+5.; }
        else { ++rejected; next=now+rejected; }
    }
};
struct Book {
    std::unordered_map<uint64_t,Record> records;
    bool Accept(uint64_t key) {
        if (!Find(key)) return false;
        records[key].granted=true;
        return true;
    }
    bool Replica(std::string_view id,bool placed) const {
        // A permission copy is created dynamically. A placed item with the
        // same repository still has its own pickup, custody and drop history.
        if (placed) return false;
        auto it=records.find(Key(id));
        return it!=records.end() && it->second.submitted && Match(id);
    }
};
}
