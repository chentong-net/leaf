Pod::Spec.new do |s|
  s.name             = 'Image_Picker'
  s.version          = '1.0.0'
  s.summary          = 'Leaf system photo-library picker plugin.'
  s.description      = <<-DESC
Generic Leaf image picker backed by the platform photo picker.
  DESC
  s.homepage         = 'https://github.com/chentong-net/leaf'
  s.license          = { :type => 'Apache-2.0', :file => '../../../../LICENSE' }
  s.author           = { 'Leaf Team' => 'contact@chentong.net' }
  s.source           = { :git => 'https://github.com/chentong-net/leaf.git', :tag => s.version.to_s }

  s.platform         = :ios, '15.0'
  s.requires_arc     = true
  s.static_framework = true
  s.module_name      = 'Image_Picker'
  s.source_files     = 'Classes/**/*.{h,m,mm}'
  s.public_header_files = 'Classes/**/*.h'
  s.frameworks       = 'Foundation', 'UIKit', 'PhotosUI', 'UniformTypeIdentifiers', 'ImageIO', 'CoreGraphics'
  s.dependency 'Leaf_Plugin', '1.0.0'

  s.pod_target_xcconfig = {
    'DEFINES_MODULE' => 'YES'
  }
end
